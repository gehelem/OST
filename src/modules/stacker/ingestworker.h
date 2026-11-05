#ifndef STACKER_INGESTWORKER_h_
#define STACKER_INGESTWORKER_h_

#include "queueworker.h"
#include <opencv2/core.hpp>
#include <QMutex>
#include <QString>

// Pre-process stage, step 1: waits for the file at the given path to
// finish being written, reads it, and runs it through real
// pre-processing before converting it to a linear float buffer -
// hot-pixel removal and master dark subtraction (both on the raw,
// still-bayered-if-applicable single-channel buffer, same order ALS's
// own pipeline uses: HotPixelRemover -> RemoveDark -> Debayer), then
// debayer if the file has a BAYERPAT header. The live preview is
// published from the stack result (StackWorker), not from here -
// showing each raw incoming frame would be confusing since it isn't
// what the module is stacking towards.
class IngestWorker : public QueueWorker
{
        Q_OBJECT
    public:
        using QueueWorker::QueueWorker;

        // Thread-safe setter (called from Stacker's own thread) -
        // read back once per frame at the top of process(), via
        // mConfigMutex, into plain local copies used for the rest of
        // that frame's processing.
        void setPreprocessConfig(bool hotPixelRemoval, bool useMasterDark, const QString &masterDarkPath);

    signals:
        void conversionFailed(QString path, QString reason);
        // Diagnostic: lets Gilles confirm from the log whether a given
        // frame was actually recognized as Bayer data and what channel
        // count came out the other end, instead of guessing why a
        // stack looks mono.
        void preprocessDiagnostics(QString path, bool bayered, int outputChannels);

    protected:
        QVariant process(const QVariant &item) override;

    private:
        // Loads and caches the master dark (as a linear CV_32F mono
        // buffer) the first time it's needed, or whenever the
        // configured path changes. Only ever touched from this
        // worker's own thread (inside process()), same as
        // StackWorker's own mAccumulator/mReferenceFrame.
        bool ensureMasterDarkLoaded(const QString &path, QString &error);

        QMutex mConfigMutex;
        bool mHotPixelRemovalEnabled = false;
        bool mUseMasterDark = false;
        QString mMasterDarkPath;

        cv::Mat mMasterDark;
        QString mMasterDarkLoadedPath;
};

#endif
