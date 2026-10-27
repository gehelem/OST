#include "stackworker.h"
#include "stackerframe.h"
#include "stackresetsentinel.h"
#include <sepframealigner.h>
#include <opencvframealigner.h>

StackWorker::StackWorker(QString name, StackQueue *input, StackQueue *output, QObject *parent)
    : QueueWorker(name, input, output, parent)
    , mSepAligner(std::make_unique<SepFrameAligner>())
    , mOpenCvAligner(std::make_unique<OpenCvFrameAligner>())
{
}

void StackWorker::setAlignmentEnabled(bool enabled)
{
    mAlignmentEnabled = enabled;
}

void StackWorker::setAlignmentBackend(AlignmentBackend backend)
{
    mAlignmentBackend = backend;
}

QVariant StackWorker::process(const QVariant &item)
{
    if (item.canConvert<StackResetSentinel>())
    {
        mAccumulator.reset();
        mReferenceFrame = cv::Mat();
        emit stackSizeChanged(0);
        return QVariant();
    }

    if (!item.canConvert<StackerFrame>())
    {
        return QVariant();
    }

    StackerFrame frame = item.value<StackerFrame>();
    cv::Mat toStack = frame.data;

    if (mReferenceFrame.empty())
    {
        // First frame of the session becomes the alignment anchor -
        // same anchor the accumulator itself uses for its first frame,
        // so it's never aligned against anything.
        mReferenceFrame = frame.data.clone();
    }
    else if (mAlignmentEnabled)
    {
        const FrameAligner *aligner = mAlignmentBackend == AlignmentBackend::Sep
                                       ? mSepAligner.get() : mOpenCvAligner.get();
        cv::Mat aligned;
        if (!aligner->align(frame.data, mReferenceFrame, aligned))
        {
            emit alignmentFailed(frame.origin);
            return QVariant();
        }
        toStack = aligned;
    }

    if (!mAccumulator.addFrame(toStack))
    {
        return QVariant();
    }

    emit stackSizeChanged(mAccumulator.size());

    StackerFrame result;
    result.data = mAccumulator.result();
    result.origin = frame.origin;
    return QVariant::fromValue(result);
}
