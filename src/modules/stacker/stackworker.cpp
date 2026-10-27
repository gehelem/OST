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
        // so it's never aligned against anything. Both backends cache
        // their reference-side analysis now rather than redoing it
        // on every frame - whichever one is actually selected when
        // alignment is turned on, so switching backend mid-session
        // doesn't need a fresh reference first.
        mReferenceFrame = frame.data.clone();
        mSepAligner->setReference(mReferenceFrame);
        mOpenCvAligner->setReference(mReferenceFrame);
    }
    else if (mAlignmentEnabled)
    {
        const bool useSep = mAlignmentBackend == AlignmentBackend::Sep;
        const FrameAligner *aligner = useSep ? mSepAligner.get() : mOpenCvAligner.get();

        FrameAlignerDiagnostics diagnostics;
        cv::Mat aligned;
        const bool ok = aligner->align(frame.data, aligned, diagnostics);
        emit alignmentDiagnostics(frame.origin, useSep ? "sep" : "opencv",
                                   diagnostics.frameFeatures, diagnostics.referenceFeatures,
                                   diagnostics.frameTriangles, diagnostics.referenceTriangles,
                                   diagnostics.matchedTrianglePairs,
                                   diagnostics.correspondences, diagnostics.inliers);
        if (!ok)
        {
            emit alignmentFailed(frame.origin);
            return QVariant();
        }
        toStack = aligned;
    }

    if (!mAccumulator.addFrame(toStack))
    {
        emit frameRejected(frame.origin, "frame shape/type doesn't match the session's reference");
        return QVariant();
    }

    emit stackSizeChanged(mAccumulator.size());

    StackerFrame result;
    result.data = mAccumulator.result();
    result.origin = frame.origin;
    return QVariant::fromValue(result);
}
