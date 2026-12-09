#include "solverhostclient.h"
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QThread>
#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <unistd.h>
#endif

// Covers the whole round-trip, not just the child's own internal safety
// net (solverhost.cpp's 20s/30s QTimer inside its own QEventLoop) - that
// one only fires once the child reaches its solve/extraction loop, so a
// child stuck before that point (or whose event loop never spins at all)
// would otherwise leave the caller waiting forever.
static constexpr int kClientTimeoutMs = SolverHostProtocol::kParentSolverTimeoutMs;

SolverHostClient::SolverHostClient(QString webroot, QString label, QObject *parent)
    : QObject(parent), mWebroot(std::move(webroot)), mLabel(std::move(label))
{
    // Same cross-thread reasoning as the timer send()/ensureProcess()
    // bounce themselves onto this object's own thread for - a timer
    // started from the wrong thread never fires.
    mTimeoutTimer = new QTimer(this);
    mTimeoutTimer->setSingleShot(true);
    connect(mTimeoutTimer, &QTimer::timeout, this, &SolverHostClient::onTimeout);
}

SolverHostClient::~SolverHostClient()
{
    release();
}

QString SolverHostClient::writeAnalysisBuffer(const uint8_t *buffer, qint64 size)
{
    QString path = QString("/dev/shm/ostsolver-%1-%2.raw").arg(mLabel).arg(QCoreApplication::applicationPid());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(reinterpret_cast<const char *>(buffer), size);
    return path;
}

QProcess *SolverHostClient::ensureProcess()
{
    if (mProc)
        return mProc;

    // send()/release() can be called from a thread other than this
    // object's own - QProcess is a QObject parented to `this`, so
    // creating it from the wrong thread hits Qt's own parent/child
    // thread-affinity check.
    if (QThread::currentThread() != thread())
    {
        QProcess *result = nullptr;
        QMetaObject::invokeMethod(this, [this, &result]() { result = ensureProcess(); }, Qt::BlockingQueuedConnection);
        return result;
    }

    mProc = new QProcess(this);
    mProc->setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_UNIX
    // setChildProcessModifier() (Qt 6.0, Unix-only) runs between fork()
    // and exec(), async-signal-safe calls only. Marking every descriptor
    // above stderr close-on-exec here, parent-side, closes a gap
    // solverhost.cpp's own startup cleanup cannot: nothing in the child -
    // not the dynamic loader, not Qt's static initializers, not a crash
    // before main() even runs - ever sees the parent's sockets.
    // solverhost.cpp's own cleanup stays as a second guard.
    mProc->setChildProcessModifier([]()
    {
#ifdef CLOSE_RANGE_CLOEXEC
        if (::close_range(3, ~0U, CLOSE_RANGE_CLOEXEC) == 0)
            return;
#endif
        const long maxFd = ::sysconf(_SC_OPEN_MAX);
        for (long fd = 3; fd < maxFd; ++fd)
            ::fcntl(int(fd), F_SETFD, FD_CLOEXEC);
    });
#endif
    connect(mProc, &QProcess::readyReadStandardOutput, this, &SolverHostClient::onProcessOutput);
    // A crash (or kill from outside release(), e.g. an OOM kill) must not
    // leave a caller waiting forever for a reply that will never come.
    connect(mProc, &QProcess::finished, this,
            [this](int, QProcess::ExitStatus status)
    {
        if (mPendingCallback)
        {
            mTimeoutTimer->stop();
            auto cb = mPendingCallback;
            mPendingCallback = nullptr;
            if (!mPendingShmPath.isEmpty())
                QFile::remove(mPendingShmPath);
            QJsonObject err;
            err["ok"] = false;
            err["error"] = status == QProcess::CrashExit ? "solver process crashed" : "solver process exited unexpectedly";
            cb(err);
        }
        // This handler only ever runs for a death release() did not cause
        // (it disconnects this very signal first) - mProc must not keep
        // pointing at an already-dead process, or the next ensureProcess()
        // call would hand callers a QProcess that can never respond again
        // instead of spawning a fresh one. cb() may call release(), which
        // already deletes the process.
        if (mProc)
        {
            mProc->deleteLater();
            mProc = nullptr;
        }
    });
    QString logPath = mWebroot + "/" + mLabel + "_solver.log";
    mProc->start(QCoreApplication::applicationDirPath() + "/ostsolverhost",
                 QStringList() << "--logfile=" + logPath);
    mProc->waitForStarted(5000);
    return mProc;
}

void SolverHostClient::send(QJsonObject req, std::function<void(const QJsonObject &)> onReply)
{
    // Can be reached from a thread other than this object's own -
    // proc->write() below touches the QProcess's own QSocketNotifiers,
    // which only ever work from the object's own thread. The whole body
    // is bounced in one go, same reasoning as ensureProcess() above.
    if (QThread::currentThread() != thread())
    {
        QMetaObject::invokeMethod(this, [this, req, onReply]() mutable { send(std::move(req), std::move(onReply)); },
                                   Qt::QueuedConnection);
        return;
    }

    QProcess *proc = ensureProcess();
    mPendingRequestId = mNextRequestId++;
    req["id"] = mPendingRequestId;
    if (req.contains("imagePath"))
        mPendingShmPath = req["imagePath"].toString();
    mPendingCallback = std::move(onReply);

    proc->write(QJsonDocument(req).toJson(QJsonDocument::Compact) + "\n");
    mTimeoutTimer->start(kClientTimeoutMs);
}

void SolverHostClient::onProcessOutput()
{
    QProcess *proc = qobject_cast<QProcess *>(sender());
    if (!proc)
        return;
    mRecvBuf += proc->readAllStandardOutput();
    int nl;
    while ((nl = mRecvBuf.indexOf('\n')) >= 0)
    {
        QByteArray line = mRecvBuf.left(nl);
        mRecvBuf.remove(0, nl + 1);
        if (line.trimmed().isEmpty())
            continue;
        QJsonObject obj = QJsonDocument::fromJson(line).object();
        if (obj.contains("hello"))
        {
            // Sent once, right after spawn - see solverhost.cpp's own
            // main(). A mismatch means this binary and the child's are
            // from different builds (a partial upgrade, or a stale
            // ostsolverhost left in the install directory) - refuse it
            // outright instead of risking JSON both sides parse but
            // interpret differently.
            int ver = obj["version"].toInt(-1);
            if (ver != SolverHostProtocol::kProtocolVersion)
            {
                qWarning("SolverHostClient(%s): solver process protocol version mismatch (got %d, expected %d) - killing it",
                         qPrintable(mLabel), ver, SolverHostProtocol::kProtocolVersion);
                if (mPendingCallback)
                {
                    mTimeoutTimer->stop();
                    auto cb = mPendingCallback;
                    mPendingCallback = nullptr;
                    if (!mPendingShmPath.isEmpty())
                        QFile::remove(mPendingShmPath);
                    QJsonObject err;
                    err["ok"] = false;
                    err["error"] = "solver protocol version mismatch";
                    cb(err);
                }
                release();
            }
            continue;
        }
        if (!mPendingCallback)
            continue;
        if (obj["id"].toInt(-1) != mPendingRequestId)
            continue; // stray/unrelated line - drop it, same as before
        mTimeoutTimer->stop();
        auto cb = mPendingCallback;
        mPendingCallback = nullptr;
        if (!mPendingShmPath.isEmpty())
            QFile::remove(mPendingShmPath);
        cb(obj);
    }
}

void SolverHostClient::onTimeout()
{
    if (!mPendingCallback)
        return;
    auto cb = mPendingCallback;
    mPendingCallback = nullptr;
    if (!mPendingShmPath.isEmpty())
        QFile::remove(mPendingShmPath);
    QJsonObject err;
    err["ok"] = false;
    err["error"] = "solver process unresponsive";
    cb(err);
    release();
}

void SolverHostClient::release()
{
    mTimeoutTimer->stop();
    if (!mProc)
        return;
    // Disconnect first: readyReadStandardOutput/finished could otherwise
    // still fire once more (any already-queued event) with mProc already
    // nulled out below.
    disconnect(mProc, nullptr, this, nullptr);
    // Only reached with mPendingCallback still set when it was discarded
    // unfired (an abort) - every path that actually invokes it already
    // deletes mPendingShmPath's file itself.
    if (mPendingCallback && !mPendingShmPath.isEmpty())
        QFile::remove(mPendingShmPath);
    mPendingCallback = nullptr;
    QProcess *proc = mProc;
    mProc = nullptr;
    // kill() is async and the child is normally still alive here (blocked
    // reading its next stdin command) - deleting proc right away races its
    // actual exit. Deleting from the process's own finished() instead
    // guarantees it is really gone; a crashed child is already NotRunning
    // by the time release() runs (via the finished handler in
    // ensureProcess()), so finished() would never fire again - delete it
    // directly in that case instead.
    if (proc->state() == QProcess::NotRunning)
    {
        proc->deleteLater();
    }
    else
    {
        connect(proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), proc, &QObject::deleteLater);
        proc->kill();
    }
}
