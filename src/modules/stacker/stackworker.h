#ifndef STACKER_STACKWORKER_h_
#define STACKER_STACKWORKER_h_

#include "queueworker.h"
#include <stackaccumulator.h>
#include <QImage>

// Align+stack stage - stacking half only for now. No alignment yet
// (a later milestone): frames are accumulated as they arrive, so this
// only produces a correct result for a fixed/tracked field; anything
// that drifts between frames will blur without alignment in front of
// it.
//
// mAccumulator is owned by and only ever touched from this worker's
// own thread (inside process()) - no external setMode()/reset() is
// exposed yet, since doing that safely needs a queue-sentinel rather
// than a cross-thread call. See notes/NOTES-backend-stacker-module.md.
class StackWorker : public QueueWorker
{
        Q_OBJECT
    public:
        using QueueWorker::QueueWorker;

    signals:
        void stackSizeChanged(int size);
        // Min-max normalized to 8 bits for display only - the
        // canonical linear result (StackAccumulator::result()) is
        // never touched. Stands in for the real auto-stretch that
        // lands with post-processing in a later milestone.
        void stackPreviewReady(QImage preview);

    protected:
        QVariant process(const QVariant &item) override;

    private:
        StackAccumulator mAccumulator;
};

#endif
