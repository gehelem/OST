#ifndef FRAMEALIGNER_h_
#define FRAMEALIGNER_h_

#include <opencv2/core.hpp>
#include <vector>

// Aligns a frame onto a fixed reference by fitting a similarity
// transform (translation + rotation + uniform scale) from point
// correspondences a backend finds, then warping the frame into the
// reference's frame. Both backends must cover rotation (field
// rotation on alt-az/EAA setups) - see
// notes/NOTES-backend-stacker-module.md. This is deliberately not
// guider's startracker::match(): that one solves translation only, by
// design, since a guide star field never rotates between two guiding
// exposures.
class FrameAligner
{
    public:
        virtual ~FrameAligner() = default;

        // Called once per session, when the reference frame is set
        // (or reset) - lets a backend precompute/cache whatever it
        // needs from the reference once instead of redoing identical
        // work on every incoming frame, since the reference never
        // changes within a session.
        void setReference(const cv::Mat &reference);

        // Returns false (aligned left untouched) if too few
        // correspondences were found, the fit didn't converge, or too
        // few of them turned out to be RANSAC inliers to trust the
        // result - callers should drop the frame rather than stack a
        // confidently wrong warp.
        bool align(const cv::Mat &frame, cv::Mat &aligned) const;

    protected:
        // Backend-specific: caches whatever it needs from the
        // reference frame (star list, descriptors, ...).
        virtual void cacheReference(const cv::Mat &reference) = 0;

        // Backend-specific: finds point correspondences between frame
        // and the cached reference. Parallel vectors, same length -
        // index i in framePoints corresponds to index i in
        // referencePoints.
        virtual bool findCorrespondences(const cv::Mat &frame,
                                          std::vector<cv::Point2f> &framePoints,
                                          std::vector<cv::Point2f> &referencePoints) const = 0;

    private:
        cv::Size mReferenceSize;
};

#endif
