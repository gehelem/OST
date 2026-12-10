#ifndef STACKER_STACKWORKER_h_
#define STACKER_STACKWORKER_h_

#include "queueworker.h"
#include <stackaccumulator.h>
#include <framealigner.h>

#include <QString>
#include <atomic>
#include <memory>

// Align+stack stage. Frames are optionally aligned against the first
// frame of the session before being accumulated - without it, this
// only produces a correct result for a fixed/tracked field; anything
// that drifts (including field rotation) between frames would blur
// otherwise.
//
// The preview JPEG and image.image stats/histogram are no longer
// produced here - Stacker re-reads the saved FITS through fileio once
// SaveWorker::saveComplete fires, which gives the same auto-stretch/
// stats/histogram pipeline every other module already uses.
//
// mAccumulator and mReferenceFrame are owned by and only ever touched
// from this worker's own thread (inside process()). Reset goes
// through a StackResetSentinel pushed onto the input queue rather
// than a direct cross-thread call - see
// notes/NOTES-backend-stacker-module.md. Alignment enabled/backend are
// plain atomics instead: unlike the accumulator, picking up a changed
// setting one frame late has no correctness impact.
class StackWorker : public QueueWorker
{
        Q_OBJECT
    public:
        enum class AlignmentBackend { Sep, OpenCv };

        // epoch: Stacker's own session counter, read live in process()
        // to drop a stale frame (see Stacker::mEpoch) - never written
        // here, only compared against StackerFrame::epoch. webroot/
        // label are forwarded to mSepAligner's own SolverHostClient
        // (see sepframealigner.h) for its solver log filename.
        StackWorker(QString name, StackQueue *input, StackQueue *output,
                    const std::atomic<quint64> *epoch, QString webroot, QString label,
                    QObject *parent = nullptr);

        void setAlignmentEnabled(bool enabled);
        void setAlignmentBackend(AlignmentBackend backend);

    signals:
        void stackSizeChanged(int size);
        void alignmentFailed(QString origin);
        // mAccumulator.addFrame() rejected the frame - shape/type
        // doesn't match the session's reference (e.g. a mid-session
        // resolution change on the input source).
        void frameRejected(QString origin, QString reason);
        // Fired after every alignment attempt, success or failure -
        // feature/triangle/correspondence/inlier counts, so a failure
        // can actually be diagnosed instead of just logged as such.
        // Plain ints rather than FrameAlignerDiagnostics itself: this
        // crosses threads (queued connection), and a plain struct
        // would need its own Q_DECLARE_METATYPE/registration for
        // that - not worth it for a handful of ints.
        void alignmentDiagnostics(QString origin, QString backend, int frameFeatures, int referenceFeatures,
                                   int frameTriangles, int referenceTriangles, int matchedTrianglePairs,
                                   int correspondences, int inliers);

    protected:
        QVariant process(const QVariant &item) override;

    private:
        StackAccumulator mAccumulator;
        cv::Mat mReferenceFrame;

        std::atomic<bool> mAlignmentEnabled { false };
        std::atomic<AlignmentBackend> mAlignmentBackend { AlignmentBackend::Sep };

        std::unique_ptr<FrameAligner> mSepAligner;
        std::unique_ptr<FrameAligner> mOpenCvAligner;

        const std::atomic<quint64> *mEpoch;
};

#endif
