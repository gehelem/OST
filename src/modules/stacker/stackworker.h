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

        StackWorker(QString name, StackQueue *input, StackQueue *output, QObject *parent = nullptr);

        void setAlignmentEnabled(bool enabled);
        void setAlignmentBackend(AlignmentBackend backend);

    signals:
        void stackSizeChanged(int size);
        void alignmentFailed(QString origin);
        // mAccumulator.addFrame() rejected the frame - shape/type
        // doesn't match the session's reference (e.g. a mid-session
        // resolution change on the input source).
        void frameRejected(QString origin, QString reason);

    protected:
        QVariant process(const QVariant &item) override;

    private:
        StackAccumulator mAccumulator;
        cv::Mat mReferenceFrame;

        std::atomic<bool> mAlignmentEnabled { false };
        std::atomic<AlignmentBackend> mAlignmentBackend { AlignmentBackend::Sep };

        std::unique_ptr<FrameAligner> mSepAligner;
        std::unique_ptr<FrameAligner> mOpenCvAligner;
};

#endif
