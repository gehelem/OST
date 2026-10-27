#ifndef STACKER_STACKWORKER_h_
#define STACKER_STACKWORKER_h_

#include "queueworker.h"
#include <stackaccumulator.h>

// Align+stack stage - stacking half only for now. No alignment yet
// (a later milestone): frames are accumulated as they arrive, so this
// only produces a correct result for a fixed/tracked field; anything
// that drifts between frames will blur without alignment in front of
// it.
//
// The preview JPEG and image.image stats/histogram are no longer
// produced here - Stacker re-reads the saved FITS through fileio once
// SaveWorker::saveComplete fires, which gives the same auto-stretch/
// stats/histogram pipeline every other module already uses.
//
// mAccumulator is owned by and only ever touched from this worker's
// own thread (inside process()). Reset goes through a
// StackResetSentinel pushed onto the input queue rather than a direct
// cross-thread call - see notes/NOTES-backend-stacker-module.md.
class StackWorker : public QueueWorker
{
        Q_OBJECT
    public:
        using QueueWorker::QueueWorker;

    signals:
        void stackSizeChanged(int size);

    protected:
        QVariant process(const QVariant &item) override;

    private:
        StackAccumulator mAccumulator;
};

#endif
