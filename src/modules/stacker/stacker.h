#ifndef STACKER_MODULE_h_
#define STACKER_MODULE_h_
#include <indimodule.h>
#include <fileio.h>

#include <QFileSystemWatcher>
#include <QSet>
#include <atomic>

#if defined(STACKER_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

class StackQueue;
class QueueWorker;
class IngestWorker;
class StackWorker;
class SaveWorker;

class MODULE_INIT Stacker : public IndiModule
{
        Q_OBJECT

    public:
        Stacker(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Stacker();

        // getWebroot() isn't valid until Controller::loadModule() sets
        // it, right after construction - anything that needs it (the
        // FITS save path) is wired here instead.
        void onAfterInit(void) override;

    public slots:
        void onExternalEvent(OST::ExtEvent event) override;

    protected:
        void onStretchModeChanged() override;

    private slots:
        void onFolderChanged(const QString &path);
        void onConversionFailed(QString path, QString reason);
        void onStackSizeChanged(int size);
        // Re-reads the just-saved FITS through fileio and republishes
        // image.image (stats + histogram) and the preview jpeg - the
        // same loadFits()/ImgStats()/getRawQImage() pipeline every
        // other module already uses, run here on Stacker's own thread
        // rather than passing fileio's rich ImgData across threads.
        void onStackSaved(QString path);
        void onSaveFailed(QString path);
        void onAlignmentFailed(QString origin);
        void onFrameRejected(QString origin, QString reason);
        void onAlignmentDiagnostics(QString origin, QString backend, int frameFeatures, int referenceFeatures,
                                     int frameTriangles, int referenceTriangles, int matchedTrianglePairs,
                                     int correspondences, int inliers);
        void onPreprocessDiagnostics(QString path, bool bayered, int outputChannels);

    private:
        void updateProperty(INDI::Property property) override;
        void newBLOB(INDI::PropertyBlob pblob);

        // actions.play/pause/stop - see onExternalEvent(). Mirrors
        // ALS's start/pause/stop_session(): the pipeline threads
        // always run, only ingestion is gated by mRunning.
        void play();
        void pause();
        void stop();

        // Reconciles the folder watcher and the camera BLOB
        // subscription with the current "input"/"devices" property
        // values. Idempotent and safe to call on every related
        // property change rather than reacting to individual toggles -
        // a OneOfMany switch can arrive as several element updates
        // (see structure.fr.md), so this always converges on the
        // current state instead of racing on transient ones.
        void applyInputConfiguration();
        void startFolderWatch(const QString &path);
        void stopFolderWatch();
        void subscribeToCameraBlob(const QString &camera);

        // Pushes the current alignment.enabled / alignmentbackend.*
        // values down to the align+stack worker. Picking up a change
        // one frame late has no correctness impact (unlike the
        // accumulator reset), so this is a plain setter call, not a
        // queue sentinel.
        void applyAlignmentConfiguration();

        // Same reasoning as applyAlignmentConfiguration() - pushes
        // preprocess.* down to the pre-process worker.
        void applyPreprocessConfiguration();

        // Live queue depth / worker busy-idle state, shown in "status"
        // - lets Gilles see where a backlog actually piles up (which
        // stage can't keep up) instead of just a single frame count.
        void wireQueueStatus(StackQueue *queue, const QString &eltKey);
        void wireWorkerStatus(QueueWorker *worker, const QString &eltKey);

        // Full paths of *.fit/*.fits files currently in path, sorted.
        QStringList listFitsFiles(const QString &path) const;

        // Shared entry point for both input modes - see
        // notes/NOTES-backend-stacker-module.md: folder watch and BLOB
        // both converge on "a FITS file is available at this path".
        void ingestPath(const QString &path);

        bool mRunning = false;

        // Bumped on every Stop (not Pause - that keeps accumulating).
        // Each frame entering the pipeline is tagged with the epoch in
        // effect at that time (see ingestPath()/IngestItem); the
        // align+stack worker compares that tag against this counter's
        // current value to drop a frame whose pre-processing outlived
        // the Stop that reset the accumulator it would otherwise land
        // in - see notes/NOTES-backend-stacker-module.md.
        std::atomic<quint64> mEpoch { 0 };
        QFileSystemWatcher mFolderWatcher;
        QSet<QString> mKnownFiles;
        QString mBlobSubscribedCamera;

        // Set once in onAfterInit() - if the watched input folder is
        // also the webroot, the stack this module writes would
        // otherwise show up as a new incoming frame and get fed back
        // into its own pipeline. listFitsFiles() excludes it.
        QString mStackDestinationPath;

        // Pipeline stages: pre-process -> align+stack -> post-process
        // -> save. Each stage is one dedicated thread fed by its own
        // queue - see notes/NOTES-backend-stacker-module.md.
        StackQueue *mPreProcessQueue;
        StackQueue *mAlignStackQueue;
        StackQueue *mPostProcessQueue;
        StackQueue *mSaveQueue;

        IngestWorker *mPreProcessWorker;
        StackWorker *mAlignStackWorker;
        QueueWorker *mPostProcessWorker;
        SaveWorker *mSaveWorker;
};

extern "C" MODULE_INIT Stacker *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
