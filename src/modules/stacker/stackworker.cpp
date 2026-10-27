#include "stackworker.h"
#include "stackerframe.h"
#include "stackresetsentinel.h"

QVariant StackWorker::process(const QVariant &item)
{
    if (item.canConvert<StackResetSentinel>())
    {
        mAccumulator.reset();
        emit stackSizeChanged(0);
        return QVariant();
    }

    if (!item.canConvert<StackerFrame>())
    {
        return QVariant();
    }

    StackerFrame frame = item.value<StackerFrame>();

    if (!mAccumulator.addFrame(frame.data))
    {
        return QVariant();
    }

    emit stackSizeChanged(mAccumulator.size());

    StackerFrame result;
    result.data = mAccumulator.result();
    result.origin = frame.origin;
    return QVariant::fromValue(result);
}
