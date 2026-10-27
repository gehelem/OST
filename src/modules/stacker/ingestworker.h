#ifndef STACKER_INGESTWORKER_h_
#define STACKER_INGESTWORKER_h_

#include "queueworker.h"
#include <QImage>

// Pre-process stage, step 1: reads the frame a path points to and
// emits a preview for the owning module to publish. Basemodule's
// atomicSaveJpeg() is protected, so this worker (not a Basemodule
// itself) can't call it directly - it hands the decoded preview back
// to the module via a signal instead.
//
// Real pre-processing (debayer, hot-pixel removal, dark subtraction)
// lands in a later milestone - the item forwarded downstream is still
// the same path, unchanged.
class IngestWorker : public QueueWorker
{
        Q_OBJECT
    public:
        using QueueWorker::QueueWorker;

    signals:
        void previewReady(QImage preview);

    protected:
        QVariant process(const QVariant &item) override;
};

#endif
