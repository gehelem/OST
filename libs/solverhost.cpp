// Solver child process (issue #277 follow-up): one instance per module,
// spawned and killed by IndiModule (see ensureSolverProcess()/
// releaseSolver() in indimodule.cpp), never shared/pooled across modules.
// Running StellarSolver's work here instead of in the module's own
// address space makes releasing its memory a real, unconditional OS-level
// reclaim on process death - a plain in-process delete (QScopedPointer +
// malloc_trim) was tried first and confirmed NOT to reliably give memory
// back (glibc's malloc_trim() can only release from the top of the heap
// down to the last live allocation, and per-thread arenas compound the
// problem in a busy, multi-threaded, long-running process).
//
// Reads one JSON command per line from stdin (see solverhostprotocol.h),
// processes it (StellarSolver's own async work is driven by Qt's signal/
// slot machinery via a local QEventLoop, same as the in-process Solver
// class used to be driven from IndiModule), writes one JSON response line
// to stdout.
//
// Backend dispatch: StellarSolver already natively supports ASTAP/Watney
// (SSolver::SolverType + ExternalProgramPaths) - no custom branching
// needed for those. A genuinely external engine (e.g. Tetra3) would get
// its own dispatch branch in runSolveField() later, without changing this
// file's external protocol.
// solver.h must come before solverhostprotocol.h: it pulls in <QtCore>
// before stellarsolver's own astrometry headers get a chance to - some
// package builds of those #define a global Const macro that collides
// with QtCore's own template <class Const> (qxpfunctional.h), breaking
// the build if QtCore is included afterwards instead.
#include <solver.h>
#include "solverhostprotocol.h"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QTimer>
#include <QVector>
#include <clocale>
#include <cstdio>
#include <dirent.h>
#include <unistd.h>

using namespace SolverHostProtocol;

// Set once in main() from --logfile, read by both job runners below - one
// child process handles exactly one module's jobs for its whole lifetime,
// so there is nothing per-job to configure here.
static QString gLogFile;

static void configureLogging(Solver &solver)
{
    if (gLogFile.isEmpty())
        return;
    solver.stellarSolver.setLogLevel(LOG_MSG);
    solver.stellarSolver.setSSLogLevel(LOG_NORMAL);
    solver.stellarSolver.setProperty("LogToFile", true);
    solver.stellarSolver.setProperty("LogFileName", gLogFile);
    // LogToFile/LogFileName above only feed astrometry.net's own C-level
    // logger, used while actually solving - StellarSolver's own extractor
    // diagnostics (star counts, filtering, background stats) only ever
    // reach us as the logOutput/solverLog Qt signal, with nothing writing
    // it to a file. A findstars-only job (no solve) never touched the
    // former path at all, so it never got a log file either.
    QObject::connect(&solver, &Solver::solverLog, &solver, [](QString &text)
    {
        QFile f(gLogFile);
        if (f.open(QIODevice::Append | QIODevice::Text))
            QTextStream(&f) << text << "\n";
    });
}

static bool loadImageBuffer(const QString &path, qint64 expectedSize, QByteArray &out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    out = f.readAll();
    f.close();
    return out.size() == expectedSize;
}

static QJsonObject runFindStars(const QJsonObject &req)
{
    FITSImage::Statistic stats = statisticFromJson(req["stats"].toObject());
    int zones = req["zones"].toInt(1);
    QByteArray buf;
    if (!loadImageBuffer(req["imagePath"].toString(), pixelBufferSize(stats), buf))
    {
        QJsonObject err;
        err["ok"] = false;
        err["error"] = "failed to load image buffer";
        return err;
    }

    Solver solver;
    configureLogging(solver);
    solver.ResetSolver(stats, reinterpret_cast<uint8_t *>(buf.data()), zones);

    QEventLoop loop;
    bool ok = false, failed = false;
    QObject::connect(&solver, &Solver::successSEP, &loop, [&]() { ok = true; loop.quit(); });
    QObject::connect(&solver, &Solver::failSEP, &loop, [&]() { failed = true; loop.quit(); });
    QTimer::singleShot(SolverHostProtocol::kFindStarsTimeoutMs, &loop, &QEventLoop::quit); // safety net

    SSolver::Parameters params = req.contains("params")
                                  ? parametersFromJson(req["params"].toObject())
                                  : solver.stellarSolverProfiles[0];
    solver.FindStars(params);
    loop.exec();

    // Neither signal fired - the safety-net QTimer did, meaning the job
    // may still be running in the background. abortAndWait() blocks
    // until it's actually safe to let `solver` (and the buffer its job
    // reads from) be destroyed on return, instead of risking a
    // use-after-free on whatever thread StellarSolver is still using.
    if (!ok && !failed)
        solver.stellarSolver.abortAndWait();

    QJsonObject resp;
    if (!ok || failed)
    {
        resp["ok"] = false;
        resp["error"] = failed ? "findstars failed" : "findstars timed out";
        return resp;
    }
    resp["ok"] = true;
    QJsonArray stars;
    for (const auto &s : solver.stars)
        stars.append(starToJson(s));
    resp["stars"] = stars;
    resp["hfrAvg"] = solver.HFRavg;
    resp["hfrAvgDev"] = solver.HFRavgDev;
    resp["hfrZones"] = solver.HFRZones;
    resp["hfrAvgZone"] = floatListToJson(solver.HFRavgZone);
    resp["hfrAvgDevZone"] = floatListToJson(solver.HFRavgDevZone);
    resp["thetaAvgZone"] = floatListToJson(solver.thetaAvgZone);
    resp["thetaDevAvgZone"] = floatListToJson(solver.thetaDevAvgZone);
    resp["aAxeAvgZone"] = floatListToJson(solver.aAxeAvgZone);
    resp["bAxeAvgZone"] = floatListToJson(solver.bAxeAvgZone);
    resp["eAxeAvgZone"] = floatListToJson(solver.eAxeAvgZone);
    return resp;
}

static QJsonObject runSolveField(const QJsonObject &req)
{
    FITSImage::Statistic stats = statisticFromJson(req["stats"].toObject());
    QByteArray buf;
    if (!loadImageBuffer(req["imagePath"].toString(), pixelBufferSize(stats), buf))
    {
        QJsonObject err;
        err["ok"] = false;
        err["error"] = "failed to load image buffer";
        return err;
    }

    Solver solver;
    configureLogging(solver);
    solver.ResetSolver(stats, reinterpret_cast<uint8_t *>(buf.data()));

    // Index folders are a persistent StellarSolver setting, untouched by
    // ResetSolver() - safe to set before the solve call. Search hints
    // (position/scale) are NOT: StellarSolver::loadNewImageBuffer()
    // (called from inside ResetSolver(), just above) unconditionally
    // resets them, so they must be set after that point, which they are
    // here (same ordering rule IndiModule::solveField() used to document
    // for its buildParams callers).
    if (req.contains("indexFolders"))
    {
        QStringList folders;
        for (const auto &v : req["indexFolders"].toArray())
            folders << v.toString();
        solver.stellarSolver.setIndexFolderPaths(folders);
    }
    if (req.value("useScale").toBool(false))
    {
        solver.stellarSolver.setProperty("UseScale", true);
        solver.stellarSolver.setSearchScale(req["scaleLow"].toDouble(), req["scaleHigh"].toDouble(),
                                             ScaleUnits::ARCSEC_PER_PIX);
    }
    if (req.contains("searchRaDeg"))
    {
        solver.stellarSolver.setProperty("UsePosition", true);
        solver.stellarSolver.setSearchPositionInDegrees(req["searchRaDeg"].toDouble(), req["searchDecDeg"].toDouble());
    }

    QEventLoop loop;
    bool ok = false, failed = false;
    QObject::connect(&solver, &Solver::successSolve, &loop, [&]() { ok = true; loop.quit(); });
    QObject::connect(&solver, &Solver::failSolve, &loop, [&]() { failed = true; loop.quit(); });
    QTimer::singleShot(SolverHostProtocol::kSolveFieldTimeoutMs, &loop, &QEventLoop::quit); // safety net

    SSolver::Parameters params = req.contains("params")
                                  ? parametersFromJson(req["params"].toObject())
                                  : solver.stellarSolverProfiles[0];

    // Temporary diagnostic for issue #277's solveField() investigation -
    // dumps the exact hints/parameters this run actually uses, since the
    // call sequence matches the pre-migration in-process code field for
    // field and still floundered. Remove once the discrepancy is found.
    if (!gLogFile.isEmpty())
    {
        QFile dbg(gLogFile);
        if (dbg.open(QIODevice::Append | QIODevice::Text))
        {
            QTextStream dbgOut(&dbg);
            dbgOut << "--- solveField diag ---\n";
            dbgOut << "useScale=" << req.value("useScale").toBool(false)
                   << " scaleLow=" << req.value("scaleLow").toDouble()
                   << " scaleHigh=" << req.value("scaleHigh").toDouble() << "\n";
            dbgOut << "usePosition=" << req.contains("searchRaDeg")
                   << " searchRaDeg=" << req.value("searchRaDeg").toDouble()
                   << " searchDecDeg=" << req.value("searchDecDeg").toDouble() << "\n";
            dbgOut << "indexFolders=" << QJsonDocument(req.value("indexFolders").toArray()).toJson(QJsonDocument::Compact) << "\n";
            dbgOut << "params.search_radius=" << params.search_radius
                   << " minwidth=" << params.minwidth << " maxwidth=" << params.maxwidth
                   << " downsample=" << params.downsample << " autoDownsample=" << params.autoDownsample
                   << " inParallel=" << params.inParallel << " multiAlgorithm=" << params.multiAlgorithm
                   << " resort=" << params.resort
                   << " logratio_tokeep=" << params.logratio_tokeep
                   << " logratio_totune=" << params.logratio_totune
                   << " logratio_tosolve=" << params.logratio_tosolve << "\n";
            dbgOut << "image: width=" << stats.width << " height=" << stats.height
                   << " channels=" << stats.channels << " bytesPerPixel=" << stats.bytesPerPixel
                   << " bufSize=" << buf.size() << "\n";
            dbgOut.flush();
        }
    }

    solver.SolveStars(params);
    loop.exec();

    // See runFindStars()'s own comment - same use-after-free risk on a
    // timeout, same fix.
    if (!ok && !failed)
        solver.stellarSolver.abortAndWait();

    QJsonObject resp;
    if (!ok || failed)
    {
        resp["ok"] = false;
        resp["error"] = failed ? "solve failed" : "solve timed out";
        return resp;
    }
    resp["ok"] = true;
    resp["solution"] = solutionToJson(solver.stellarSolver.getSolution());
    return resp;
}

// QProcess::start() (Qt 6.4 here, no setChildProcessModifier()/
// setUnixProcessParameters() - both arrived in Qt 6.6) does not close
// the parent's other open descriptors before exec(), so this process
// inherits everything ostserver had open at spawn time - confirmed live
// via /proc/<pid>/fd: every listening/INDI socket ostserver holds,
// duplicated here with nothing of ours ever touching them. Closing
// them ourselves, first thing, is the only option available on this Qt
// version; must run before QCoreApplication's own construction, which
// opens descriptors of its own (eventfd, etc.) that do need to survive.
// fd 0/1 are this process's own stdin/stdout (the JSON protocol) and
// 2 is stderr - everything above that came from the parent.
static void closeInheritedFileDescriptors()
{
    DIR *dir = opendir("/proc/self/fd");
    if (!dir)
        return;
    QVector<int> fds;
    while (dirent *entry = readdir(dir))
    {
        bool ok = false;
        int fd = QByteArray(entry->d_name).toInt(&ok);
        if (ok && fd > 2 && fd != dirfd(dir))
            fds.append(fd);
    }
    closedir(dir);
    for (int fd : fds)
        close(fd);
}

int main(int argc, char **argv)
{
    closeInheritedFileDescriptors();
    QCoreApplication app(argc, argv);

    // QGuiApplication (used by ostserver itself) resets LC_NUMERIC to "C"
    // as part of its platform plugin setup, after construction; this bare
    // QCoreApplication does not, and QCoreApplication's own construction
    // can itself reload the system locale, so this must be set after
    // building app, not before - otherwise the astrometry.net engine
    // inherits the system locale and can parse/log RA/Dec with a decimal
    // comma instead of a point, breaking solves under locales like
    // fr_FR.UTF-8.
    std::setlocale(LC_NUMERIC, "C");

    QCommandLineParser parser;
    QCommandLineOption logfileOpt("logfile", "Solver log file path", "path", "");
    parser.addOption(logfileOpt);
    parser.process(app);
    gLogFile = parser.value(logfileOpt);

    QTextStream in(stdin);
    QTextStream out(stdout);

    // Announced first thing, before reading any command - see
    // IndiModule::onSolverProcessOutput()'s own handshake check.
    QJsonObject hello;
    hello["hello"] = true;
    hello["version"] = SolverHostProtocol::kProtocolVersion;
    out << QJsonDocument(hello).toJson(QJsonDocument::Compact) << "\n";
    out.flush();

    QString line;
    while (in.readLineInto(&line))
    {
        if (line.trimmed().isEmpty())
            continue;
        QJsonObject req = QJsonDocument::fromJson(line.toUtf8()).object();
        QString cmd = req["cmd"].toString();

        QJsonObject resp;
        if (cmd == "quit")
        {
            break;
        }
        else if (cmd == "findstars")
        {
            resp = runFindStars(req);
        }
        else if (cmd == "solvefield")
        {
            resp = runSolveField(req);
        }
        else
        {
            resp["ok"] = false;
            resp["error"] = "unknown command: " + cmd;
        }

        // Echoed back so the parent can tell this response apart from a
        // stray line on stdout - see IndiModule::onSolverProcessOutput().
        resp["id"] = req["id"];

        out << QJsonDocument(resp).toJson(QJsonDocument::Compact) << "\n";
        out.flush();
    }
    return 0;
}
