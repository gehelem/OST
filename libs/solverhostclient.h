#ifndef SOLVERHOSTCLIENT_h_
#define SOLVERHOSTCLIENT_h_
// Generic client for the ostsolverhost child process (issue #259 follow-up
// to #277) - extracted out of IndiModule's own findStars()/solveField()/
// ensureSolverProcess()/releaseSolver() so a non-IndiModule caller
// (SepFrameAligner, for live-stacking frame alignment - see
// sepframealigner.cpp) can talk to its own solver child process the same
// way, without pulling libstellarsolver6.so itself into its own module
// process. IndiModule keeps its exact previous external behavior
// (findStars()/solveField() still bounce cross-thread, still fire
// starsFound()/fieldSolved() etc.), now implemented on top of this class
// instead of duplicating all of this directly.
//
// Call send() to submit one job; its callback runs once the reply (or a
// timeout/crash/version-mismatch failure, same {"ok": false, "error": ...}
// shape either way) arrives. At most one job is ever in flight per
// instance - send() while one is already pending would overwrite
// mPendingCallback, so callers must wait for the previous callback before
// sending the next one (same constraint IndiModule's own single
// mPendingSolverCallback always had).
//
// release() kills the child process right now; callers decide for
// themselves when that should happen - IndiModule's own findStars()/
// solveField() still do it right after every single job (the point of
// moving StellarSolver's work out-of-process at all was that nothing stays
// resident between uses), while SepFrameAligner instead keeps one client
// alive for a whole live-stacking session (spawning + tearing down a
// process per incoming frame would be real, avoidable overhead there) and
// only releases it once the session ends.
#include <solverhostprotocol.h>
#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <functional>

class SolverHostClient : public QObject
{
        Q_OBJECT
    public:
        // label is used only for this instance's own solver log filename
        // (<webroot>/<label>_solver.log) - callers that already have one
        // (IndiModule's own getModuleName()) keep using it; others
        // (SepFrameAligner, no module name of its own) pass whatever
        // identifies them well enough in a log listing.
        SolverHostClient(QString webroot, QString label, QObject *parent = nullptr);
        ~SolverHostClient() override;

        // Writes a raw pixel buffer to a fresh /dev/shm file dedicated to
        // this process+label, returning its path - the caller embeds it
        // in its own request's "imagePath" field and is responsible for
        // deleting it once consumed (same contract IndiModule's own
        // writeAnalysisBuffer() always had).
        QString writeAnalysisBuffer(const uint8_t *buffer, qint64 size);

        // req must already carry every field the child expects except
        // "id" - send() assigns and stamps it in before writing. Spawns
        // the child first if this is the first call since construction or
        // since the last release(). Thread-safe: bounces itself onto this
        // object's own thread first if called from another one, same
        // reasoning/mechanism as IndiModule's own cross-thread calls
        // (QProcess/QSocketNotifier thread-affinity).
        void send(QJsonObject req, std::function<void(const QJsonObject &)> onReply);

        // Kills the child (if any) right now and forgets about it - the
        // next send() spawns a fresh one. Discards any in-flight callback
        // unfired (same as IndiModule's own releaseSolver() called mid-
        // flight, e.g. a module-level abort).
        void release();

    private slots:
        void onProcessOutput();
        void onTimeout();

    private:
        QProcess *ensureProcess();

        QString mWebroot;
        QString mLabel;
        QProcess *mProc = nullptr;
        QByteArray mRecvBuf;
        // At most one job is ever in flight per child (the child's own
        // main loop handles one command at a time).
        std::function<void(const QJsonObject &)> mPendingCallback;
        int mNextRequestId = 1;
        int mPendingRequestId = -1;
        // Deleted by whichever path actually invokes mPendingCallback
        // (response, timeout, crash); release() called while a request is
        // still in flight discards the callback unfired instead, so it
        // must delete this itself to avoid leaking the file.
        QString mPendingShmPath;
        QTimer *mTimeoutTimer = nullptr;
};

#endif
