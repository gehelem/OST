#include "stackworker.h"
#include "stackerframe.h"
#include "stackresetsentinel.h"
#include <sepframealigner.h>
#include <opencvframealigner.h>

StackWorker::StackWorker(QString name, StackQueue *input, StackQueue *output,
                          const std::atomic<quint64> *epoch, QString webroot, QString label,
                          QObject *parent)
    : QueueWorker(name, input, output, parent)
    , mSepAligner(std::make_unique<SepFrameAligner>(std::move(webroot), std::move(label)))
    , mOpenCvAligner(std::make_unique<OpenCvFrameAligner>())
    , mEpoch(epoch)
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
        emit frameRejected("<unknown>", "item is neither a StackResetSentinel nor a StackerFrame - dropped");
        return QVariant();
    }

    StackerFrame frame = item.value<StackerFrame>();

    if (frame.epoch != mEpoch->load())
    {
        // Finished pre-processing after the session it was captured
        // under was already Stopped (and the accumulator reset) -
        // dropping it here, rather than letting it fall through to
        // mReferenceFrame.empty() below, is what actually closes the
        // race: it would otherwise silently become the next session's
        // alignment reference.
        emit frameRejected(frame.origin, "frame belongs to a session already stopped - dropped");
        return QVariant();
    }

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
        // Spelled out (channels in particular) rather than a generic
        // "doesn't match" - the session's reference frame fixes the
        // format for the whole stack (same source, same debayer
        // decision, should never change mid-session), so a mismatch
        // here almost always means one specific frame's channel count
        // diverged from the reference (e.g. a non-Bayer file mixed
        // into an otherwise-Bayer sequence) - exactly the failure mode
        // that silently reduces a whole session to just the reference
        // frame, with every real frame afterwards dropped here.
        emit frameRejected(frame.origin,
                            QString("frame is %1x%2, %3 channel(s) - session reference is %4x%5, %6 channel(s)")
                            .arg(toStack.cols).arg(toStack.rows).arg(toStack.channels())
                            .arg(mReferenceFrame.cols).arg(mReferenceFrame.rows).arg(mReferenceFrame.channels()));
        return QVariant();
    }

    emit stackSizeChanged(mAccumulator.size());

    StackerFrame result;
    result.data = mAccumulator.result();
    result.origin = frame.origin;
    return QVariant::fromValue(result);
}
