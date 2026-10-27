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

        // Returns false (aligned left untouched) if too few
        // correspondences were found or the fit didn't converge -
        // callers should drop the frame rather than stack a garbage
        // warp.
        bool align(const cv::Mat &frame, const cv::Mat &reference, cv::Mat &aligned) const;

    protected:
        // Backend-specific: finds point correspondences between frame
        // and reference. Parallel vectors, same length - index i in
        // framePoints corresponds to index i in referencePoints.
        virtual bool findCorrespondences(const cv::Mat &frame, const cv::Mat &reference,
                                          std::vector<cv::Point2f> &framePoints,
                                          std::vector<cv::Point2f> &referencePoints) const = 0;
};

#endif
