#include "stacker.h"
#include "stackqueue.h"
#include "queueworker.h"
#include "passthroughworker.h"
#include "ingestitem.h"
#include "ingestworker.h"
#include "stackworker.h"
#include "saveworker.h"
#include "stackresetsentinel.h"
#include "version.cc"
#include <QDir>
#include <QDateTime>
#include <QFileInfo>
#include <memory>

Stacker *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Stacker *basemodule = new Stacker(name, label, profile, availableModuleLibs);
    return basemodule;
}

Stacker::Stacker(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)
{
    loadOstPropertiesFromFile(":stacker.json");

    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Live stacking module (folder watch or camera BLOB input)");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("template", "stacker");

    giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);

    giveMeAnActions();
    OST::PropertyMulti *actions = getProperty("actions");
    actions->setRule(OST::SwitchsRule::AtMostOne);

    OST::ElementBool *playBtn = new OST::ElementBool("play", "Play", "10", "");
    playBtn->setValue(false, false);
    playBtn->setDirectEdit(true);
    playBtn->setPreIcon("play_arrow");
    actions->addElt(playBtn);

    OST::ElementBool *pauseBtn = new OST::ElementBool("pause", "Pause", "20", "");
    pauseBtn->setValue(false, false);
    pauseBtn->setDirectEdit(true);
    pauseBtn->setPreIcon("pause");
    actions->addElt(pauseBtn);

    OST::ElementBool *stopBtn = new OST::ElementBool("stop", "Stop", "30", "");
    stopBtn->setValue(true, false);
    stopBtn->setDirectEdit(true);
    stopBtn->setPreIcon("stop");
    actions->addElt(stopBtn);

    // Adds "imgparms" (stretch/jpegquality) and reuses the "image"
    // property already defined in stacker.json - same shared definition
    // every other imager module gets through defineMeAsImager().
    // Preview-only (see onStackSaved()): the saved FITS stays the
    // canonical linear accumulation regardless of this setting.
    giveMeAnImage();

    mPreProcessQueue = new StackQueue(this);
    mAlignStackQueue = new StackQueue(this);
    mPostProcessQueue = new StackQueue(this);
    mSaveQueue = new StackQueue(this);

    // Pre-process, align+stack and save are real now (ingestion +
    // decode, stacking without alignment yet, and writing the linear
    // result to FITS). Post-process is still a passthrough, replaced
    // once auto-stretch/levels/color balance land (display-only, see
    // notes/NOTES-backend-stacker-module.md).
    mPreProcessWorker = new IngestWorker("pre-process", mPreProcessQueue, mAlignStackQueue, this);
    mAlignStackWorker = new StackWorker("align+stack", mAlignStackQueue, mPostProcessQueue, &mEpoch,
                                         getWebroot(), getModuleName(), this);
    mPostProcessWorker = new PassthroughWorker("post-process", mPostProcessQueue, mSaveQueue, this);
    mSaveWorker = new SaveWorker("save", mSaveQueue, nullptr, this);

    connect(mPreProcessWorker, &IngestWorker::conversionFailed, this, &Stacker::onConversionFailed);
    connect(mPreProcessWorker, &IngestWorker::preprocessDiagnostics, this, &Stacker::onPreprocessDiagnostics);
    connect(mAlignStackWorker, &StackWorker::stackSizeChanged, this, &Stacker::onStackSizeChanged);
    connect(mAlignStackWorker, &StackWorker::alignmentFailed, this, &Stacker::onAlignmentFailed);
    connect(mAlignStackWorker, &StackWorker::frameRejected, this, &Stacker::onFrameRejected);
    connect(mAlignStackWorker, &StackWorker::alignmentDiagnostics, this, &Stacker::onAlignmentDiagnostics);
    connect(mSaveWorker, &SaveWorker::saveFailed, this, &Stacker::onSaveFailed);
    connect(mSaveWorker, &SaveWorker::saveComplete, this, &Stacker::onStackSaved);

    wireQueueStatus(mPreProcessQueue, "prequeue");
    wireQueueStatus(mAlignStackQueue, "alignqueue");
    wireQueueStatus(mPostProcessQueue, "postqueue");
    wireQueueStatus(mSaveQueue, "savequeue");

    wireWorkerStatus(mPreProcessWorker, "preworker");
    wireWorkerStatus(mAlignStackWorker, "alignworker");
    wireWorkerStatus(mPostProcessWorker, "postworker");
    wireWorkerStatus(mSaveWorker, "saveworker");

    mPreProcessWorker->start();
    mAlignStackWorker->start();
    mPostProcessWorker->start();
    mSaveWorker->start();

    connect(&mFolderWatcher, &QFileSystemWatcher::directoryChanged, this, &Stacker::onFolderChanged);

    applyAlignmentConfiguration();
    applyPreprocessConfiguration();

    // Starts stopped, like every other module's actions - play() is
    // what actually arms the folder watch / BLOB subscription.
}

Stacker::~Stacker()
{
    // Stop/wait one stage at a time, source to sink - StackQueue::stop()
    // doesn't block push(), so stopping every queue up front (the
    // previous order) let a result an upstream worker was mid-way
    // through producing land in a downstream queue *after* that queue's
    // own thread had already seen "empty and stopping" and exited,
    // silently losing it (e.g. the session's last frame, on save). A
    // stage can only push once it's done, so waiting for it to fully
    // exit before stopping the next queue guarantees nothing more
    // arrives there once it's told to stop.
    mPreProcessWorker->stopWorker();
    mPreProcessWorker->wait();

    mAlignStackWorker->stopWorker();
    mAlignStackWorker->wait();

    mPostProcessWorker->stopWorker();
    mPostProcessWorker->wait();

    mSaveWorker->stopWorker();
    mSaveWorker->wait();
}

void Stacker::onAfterInit(void)
{
    IndiModule::onAfterInit();
    mStackDestinationPath = getWebroot() + "/" + getModuleName() + "_stack.fits";
    mSaveWorker->setDestinationPath(mStackDestinationPath);
}

void Stacker::onStretchModeChanged()
{
    // Re-reads the FITS already on disk from the last stack update -
    // no-op if nothing has been saved yet this session
    // (mStackDestinationPath doesn't exist on disk).
    if (!mStackDestinationPath.isEmpty() && QFileInfo::exists(mStackDestinationPath))
    {
        onStackSaved(mStackDestinationPath);
    }
}

void Stacker::onExternalEvent(OST::ExtEvent event)
{
    // onExternalEventBase already applied the incoming SV value before this
    // runs - getBool() below reads exactly what this click just set, so a
    // toggle-off click (same key, false) doesn't re-run the action below
    // (setValue()'s return only reflects min/max validity, never false for
    // a plain bool, so a key match alone used to be enough to fire these).
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "actions")
    {
        if (event.eltkey == "play" && getBool(event.prpkey, event.eltkey)
                && getEltBool("actions", "play")->setValue(true, true))
        {
            getEltBool("actions", "pause")->setValue(false, true);
            getEltBool("actions", "stop")->setValue(false, true);
            play();
        }
        if (event.eltkey == "pause" && getBool(event.prpkey, event.eltkey)
                && getEltBool("actions", "pause")->setValue(true, true))
        {
            getEltBool("actions", "play")->setValue(false, true);
            getEltBool("actions", "stop")->setValue(false, true);
            pause();
        }
        if (event.eltkey == "stop" && getBool(event.prpkey, event.eltkey)
                && getEltBool("actions", "stop")->setValue(true, true))
        {
            getEltBool("actions", "play")->setValue(false, true);
            getEltBool("actions", "pause")->setValue(false, true);
            stop();
        }
        return;
    }

    if (event.ev == OST::ExtEvType::SV &&
            (event.prpkey == "input" || event.prpkey == "devices"))
    {
        if (mRunning)
        {
            applyInputConfiguration();
        }
        return;
    }

    if (event.ev == OST::ExtEvType::SV &&
            (event.prpkey == "alignment" || event.prpkey == "alignmentbackend"))
    {
        applyAlignmentConfiguration();
        return;
    }

    if (event.ev == OST::ExtEvType::SV && event.prpkey == "preprocess")
    {
        applyPreprocessConfiguration();
    }
}

void Stacker::play()
{
    logInfo("Stacker started");
    mRunning = true;
    getEltString("status", "state")->setValue("running", true);
    applyInputConfiguration();
    // Same reasoning as applyInputConfiguration() just above: a
    // profile loaded after construction can set alignment.enabled (or
    // preprocess.*) to true without ever going through onExternalEvent
    // (that only fires on a live UI edit), leaving the worker's own
    // cached flag stuck at whatever it was synced to at construction
    // time.
    applyAlignmentConfiguration();
    applyPreprocessConfiguration();
}

void Stacker::pause()
{
    logInfo("Stacker paused");
    mRunning = false;
    getEltString("status", "state")->setValue("paused", true);
    stopFolderWatch();
}

void Stacker::stop()
{
    mRunning = false;
    stopFolderWatch();
    // Bumped before clearing anything - any frame already mid-flight
    // inside the pre-process worker was tagged with the epoch about to
    // become stale, so it gets dropped by the align+stack worker once
    // it finally arrives (see Stacker::mEpoch).
    mEpoch.fetch_add(1);
    mPreProcessQueue->clear();
    mAlignStackQueue->clear();
    mPostProcessQueue->clear();
    // Save queue intentionally left to drain - matches ALS's own
    // stop_session(), which doesn't purge its save queue either:
    // flushing already fully-processed frames to disk is harmless.

    // Starting a new session from scratch (as opposed to pause/resume,
    // which keeps accumulating) needs a fresh accumulator - otherwise
    // the next Play silently drops every frame whose shape/type
    // doesn't match whatever was accumulated before this Stop (e.g.
    // switching input source/resolution). Reset is done in order, on
    // the align+stack worker's own thread, not here.
    mAlignStackQueue->push(QVariant::fromValue(StackResetSentinel()));

    if (mSaveQueue->size() == 0)
    {
        logInfo("Stacker stopped");
        getEltString("status", "state")->setValue("idle", true);
        return;
    }

    logInfo("Stacker stopping - waiting for the save queue to drain before going idle");
    getEltString("status", "state")->setValue("stopping", true);
    // Self-disconnecting: fires once the drain reaches zero, then
    // removes itself so it doesn't also fire on every later play/stop
    // cycle's own queue activity.
    auto connection = std::make_shared<QMetaObject::Connection>();
    *connection = connect(mSaveQueue, &StackQueue::sizeChanged, this, [this, connection](int size)
    {
        if (size > 0) return;
        logInfo("Stacker stopped - save queue drained");
        getEltString("status", "state")->setValue("idle", true);
        disconnect(*connection);
    });
}

void Stacker::updateProperty(INDI::Property property)
{
    // Chain up: IndiModule::updateProperty() refreshes devices.*'s own
    // LOV on a CONNECTION change (issue #231) - overriding this method
    // entirely, as this one does, otherwise silently skips that.
    IndiModule::updateProperty(property);

    if (QString(property.getName()) == "CCD1")
    {
        newBLOB(property);
    }
}

void Stacker::newBLOB(INDI::PropertyBlob pblob)
{
    // Issue #294 - mRunning is also written from play()/pause()/stop()
    // (main thread); read it as one step via invokeOnMainThreadBlocking
    // instead of reading it directly from this (INDI) thread, same
    // pattern as every other module's own newBLOB() guard.
    bool running = invokeOnMainThreadBlocking<bool>([this]()
    {
        return mRunning;
    });
    if (!running)
    {
        return;
    }
    if (QString(pblob.getDeviceName()) != getString("devices", "camera"))
    {
        return;
    }
    if (!getEltBool("input", "blob")->value())
    {
        return;
    }

    // Kept minimal on purpose - this runs on the INDI thread. Decoding
    // happens later, on the pre-process stage's own thread, once this
    // path is popped off the queue. Same loadBlob() call as every
    // other module's own newBLOB() (e.g. inspector.cpp) - no
    // justLoadBuffer shortcut here: that skips parseHeader() too, not
    // just the stats/histogram it was meant to save, and this file's
    // own header (BAYERPAT in particular) needs to survive into the
    // FITS written to disk below for IngestWorker to see it.
    fileio image;
    image.loadBlob(pblob, 64);

    QString incomingDir = getWebroot() + "/" + getModuleName() + "/incoming";
    QDir().mkpath(incomingDir);
    QString path = incomingDir + "/" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".fits";

    FITSImage::Statistic stats = image.getStats();
    QList<fileio::Record> records = image.getRecords();
    image.saveAsFITS(path, stats, image.getImageBuffer(), FITSImage::Solution(), records, false);

    ingestPath(path);
}

void Stacker::ingestPath(const QString &path)
{
    logInfo("New frame detected: %1", {path});
    mPreProcessQueue->push(QVariant::fromValue(IngestItem{path, mEpoch.load()}));
}

QStringList Stacker::listFitsFiles(const QString &path) const
{
    QDir dir(path);
    const QStringList entries = dir.entryList(QDir::Files, QDir::Name);
    QStringList fullPaths;
    for (const QString &entry : entries)
    {
        // Matched case-insensitively ourselves rather than relying on
        // QDir's nameFilters - third-party capture tools commonly use
        // ".FITS" uppercase, see libs/fileio.cpp's own loadImage() fix
        // for the same issue.
        QString suffix = QFileInfo(entry).suffix().toLower();
        if (suffix != "fit" && suffix != "fits")
        {
            continue;
        }
        QString fullPath = dir.filePath(entry);
        if (fullPath == mStackDestinationPath)
        {
            // The watched folder can be the webroot too - without this,
            // the stack this module writes shows up as a new incoming
            // frame and gets fed back into its own pipeline.
            continue;
        }
        fullPaths.append(fullPath);
    }
    return fullPaths;
}

void Stacker::onFolderChanged(const QString &path)
{
    const QStringList files = listFitsFiles(path);
    for (const QString &fullPath : files)
    {
        if (!mKnownFiles.contains(fullPath))
        {
            mKnownFiles.insert(fullPath);
            ingestPath(fullPath);
        }
    }
}

void Stacker::applyInputConfiguration()
{
    bool wantFolder = getEltBool("input", "folder")->value();
    bool wantBlob = getEltBool("input", "blob")->value();
    QString path = getString("input", "path");
    QString camera = getString("devices", "camera");

    if (wantFolder && !path.isEmpty())
    {
        startFolderWatch(path);
    }
    else
    {
        stopFolderWatch();
    }

    if (wantBlob && !camera.isEmpty())
    {
        subscribeToCameraBlob(camera);
    }
}

void Stacker::applyAlignmentConfiguration()
{
    bool enabled = getEltBool("alignment", "enabled")->value();
    bool useOpenCv = getEltBool("alignmentbackend", "opencv")->value();

    mAlignStackWorker->setAlignmentEnabled(enabled);
    mAlignStackWorker->setAlignmentBackend(useOpenCv ? StackWorker::AlignmentBackend::OpenCv
                                           : StackWorker::AlignmentBackend::Sep);
}

void Stacker::applyPreprocessConfiguration()
{
    bool hotPixelRemoval = getEltBool("preprocess", "hotpixelremoval")->value();
    bool useMasterDark = getEltBool("preprocess", "usemasterdark")->value();
    QString masterDarkPath = getString("preprocess", "masterdarkpath");

    mPreProcessWorker->setPreprocessConfig(hotPixelRemoval, useMasterDark, masterDarkPath);
}

void Stacker::wireQueueStatus(StackQueue *queue, const QString &eltKey)
{
    connect(queue, &StackQueue::sizeChanged, this, [this, eltKey](int size)
    {
        getEltInt("status", eltKey)->setValue(size, true);
    });
}

void Stacker::wireWorkerStatus(QueueWorker *worker, const QString &eltKey)
{
    getEltLight("status", eltKey)->setValue(OST::Idle, true);
    connect(worker, &QueueWorker::busy, this, [this, eltKey]()
    {
        getEltLight("status", eltKey)->setValue(OST::Busy, true);
    });
    connect(worker, &QueueWorker::idle, this, [this, eltKey]()
    {
        getEltLight("status", eltKey)->setValue(OST::Idle, true);
    });
}

void Stacker::startFolderWatch(const QString &path)
{
    if (mFolderWatcher.directories().contains(path))
    {
        return;
    }
    stopFolderWatch();

    // Baseline: anything already in the folder when watching starts
    // (or resumes) is ignored - only files that appear afterwards are
    // ingested.
    mKnownFiles.clear();
    for (const QString &existing : listFitsFiles(path))
    {
        mKnownFiles.insert(existing);
    }

    if (mFolderWatcher.addPath(path))
    {
        logInfo("Watching folder for new frames: %1", {path});
    }
    else
    {
        logWarning("Could not watch folder: %1", {path});
    }
}

void Stacker::stopFolderWatch()
{
    const QStringList dirs = mFolderWatcher.directories();
    if (!dirs.isEmpty())
    {
        mFolderWatcher.removePaths(dirs);
    }
}

void Stacker::subscribeToCameraBlob(const QString &camera)
{
    if (mBlobSubscribedCamera == camera)
    {
        return;
    }
    connectDevice(camera);
    setBLOBMode(B_ALSO, camera.toStdString().c_str(), nullptr);
    enableDirectBlobAccess(camera.toStdString().c_str(), nullptr);
    mBlobSubscribedCamera = camera;
    logInfo("Subscribed to camera BLOB: %1", {camera});
}

void Stacker::onStackSaved(QString path)
{
    // loadImage() (not loadFits() directly) - it is the one that calls
    // generateQImage() afterwards, producing the auto-stretched
    // rawImage getRawQImage() below returns. solveOptionsFromHeader
    // is false: our stack FITS has no WCS/OBJCTRA/FOCALLEN cards
    // (synthetic, no header records written), and this module never
    // needs that plate-solving info anyway - without this, fileio
    // logs a "cannot find X" warning for each missing keyword, every
    // single frame, for a lookup nobody uses.
    fileio reader;
    reader.setStretchMode(stretchModeFromInt(getInt("imgparms", "stretch")));
    if (!reader.loadImage(path, false))
    {
        logWarning("Could not re-read saved stack: %1", {path});
        return;
    }

    logInfo("Re-read saved stack %1 - channels=%2", {path, int(reader.getStats().channels)});

    atomicSaveJpeg(reader.getRawQImage(), getWebroot() + "/" + getModuleName() + ".jpeg");

    OST::ImgData dta = reader.ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    dta.mUrlFits = getModuleName() + "_stack.fits";
    dta.isSolved = false;
    getEltImg("image", "image")->setValue(dta, true);
}

void Stacker::onConversionFailed(QString path, QString reason)
{
    logWarning("Could not use frame %1 : %2", {path, reason});
}

void Stacker::onStackSizeChanged(int size)
{
    getEltInt("stack", "size")->setValue(size, true);
    // size == 0 means the session's accumulator was just reset (Stop),
    // not a frame successfully integrated - nothing to report there.
    if (size > 0)
    {
        logInfo("Stack updated: %1 frame(s)", {size});
    }
}

void Stacker::onSaveFailed(QString path)
{
    logWarning("Could not save stack to %1", {path});
}

void Stacker::onAlignmentFailed(QString origin)
{
    logWarning("Could not align frame %1 against the session's reference - dropped", {origin});
}

void Stacker::onAlignmentDiagnostics(QString origin, QString backend, int frameFeatures, int referenceFeatures,
                                      int frameTriangles, int referenceTriangles, int matchedTrianglePairs,
                                      int correspondences, int inliers)
{
    logInfo("Alignment check (%1) for %2 - features %3 vs ref %4, triangles %5 vs ref %6, "
            "matched triangle pairs %7, correspondences %8, inliers %9",
    {backend, origin, frameFeatures, referenceFeatures, frameTriangles, referenceTriangles,
     matchedTrianglePairs, correspondences, inliers});
}

void Stacker::onFrameRejected(QString origin, QString reason)
{
    logWarning("Rejected frame %1 : %2", {origin, reason});
}

void Stacker::onPreprocessDiagnostics(QString path, bool bayered, int outputChannels)
{
    logInfo("Pre-process check for %1 - bayered=%2, output channels=%3",
    {path, bayered ? "yes" : "no", outputChannels});
}
