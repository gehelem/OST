#ifndef STACKER_INGESTWORKER_h_
#define STACKER_INGESTWORKER_h_

#include "queueworker.h"

// Pre-process stage, step 1: waits for the file at the given path to
// finish being written, reads it, and converts it to a linear float
// buffer. The live preview is published from the stack result
// (StackWorker), not from here - showing each raw incoming frame
// would be confusing since it isn't what the module is stacking
// towards.
//
// Only single-channel (mono/un-debayered) frames are handled for now
// - debayering lands in a later milestone, and nothing upstream
// produces a real 3-channel buffer yet.
//
// Real pre-processing (debayer, hot-pixel removal, dark subtraction)
// lands in a later milestone too - for now the frame forwarded
// downstream is the decoded buffer, unmodified beyond the dtype cast
// to float.
class IngestWorker : public QueueWorker
{
        Q_OBJECT
    public:
        using QueueWorker::QueueWorker;

    signals:
        void conversionFailed(QString path, QString reason);

    protected:
        QVariant process(const QVariant &item) override;
};

#endif
