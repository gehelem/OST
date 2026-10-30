#ifndef FRAMEALIGNER_h_
#define FRAMEALIGNER_h_

#include <opencv2/core.hpp>
#include <vector>

// Counts from one align() call, for diagnostic logging - lets Gilles
// see why a particular pair of frames did or didn't match (star/
// feature counts collapsing, too few surviving correspondences, too
// few RANSAC inliers...) instead of just a pass/fail. frameTriangles/
// referenceTriangles stay 0 for backends that don't build triangles
// (OpenCvFrameAligner).
struct FrameAlignerDiagnostics
{
    int frameFeatures = 0;
    int referenceFeatures = 0;
    int frameTriangles = 0;
    int referenceTriangles = 0;
    // Raw count of (frame triangle, reference triangle) pairs whose
    // ratios matched within tolerance, before vote-based dedup - lets
    // a loose tolerance (too many raw matches) be told apart from a
    // vote threshold that's letting too much through. SEP only.
    int matchedTrianglePairs = 0;
    int correspondences = 0;
    int inliers = 0;
};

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
        // changes within a session. reference may be mono or a
        // debayered 3-channel frame - correspondence-finding always
        // works on a single-channel proxy (toMono() below); only the
        // final warp touches the real, possibly multi-channel data.
        void setReference(const cv::Mat &reference);

        // Returns false (aligned left untouched) if too few
        // correspondences were found, the fit didn't converge, or too
        // few of them turned out to be RANSAC inliers to trust the
        // result - callers should drop the frame rather than stack a
        // confidently wrong warp. diagnostics is filled in either way.
        bool align(const cv::Mat &frame, cv::Mat &aligned, FrameAlignerDiagnostics &diagnostics) const;

    protected:
        // Backend-specific: caches whatever it needs from the
        // reference frame (star list, descriptors, ...).
        virtual void cacheReference(const cv::Mat &reference) = 0;

        // Backend-specific: finds point correspondences between frame
        // and the cached reference. Parallel vectors, same length -
        // index i in framePoints corresponds to index i in
        // referencePoints. Fills in whichever diagnostics fields it
        // has (correspondences/inliers are filled by align() itself).
        virtual bool findCorrespondences(const cv::Mat &frame,
                                          std::vector<cv::Point2f> &framePoints,
                                          std::vector<cv::Point2f> &referencePoints,
                                          FrameAlignerDiagnostics &diagnostics) const = 0;

    private:
        cv::Size mReferenceSize;
};

#endif
