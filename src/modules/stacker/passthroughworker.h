#ifndef STACKER_PASSTHROUGHWORKER_h_
#define STACKER_PASSTHROUGHWORKER_h_

#include "queueworker.h"

// Milestone 2 stand-in for a pipeline stage before it gets real logic:
// forwards each item unchanged. Validates the thread+queue chain in
// isolation. Replaced stage by stage as real processing lands
// (pre-process, align+stack, post-process, save).
class PassthroughWorker : public QueueWorker
{
    public:
        using QueueWorker::QueueWorker;

    protected:
        QVariant process(const QVariant &item) override
        {
            return item;
        }
};

#endif
