#include "framealigner.h"
#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

namespace
{
// estimateAffinePartial2D technically accepts 3, but 3 correspondences
// fit "perfectly" with no inlier left to reject - a handful more
// gives RANSAC something to actually be robust about.
constexpr int kMinCorrespondences = 4;

// A fit RANSAC accepted from a majority of wrong-but-mutually-
// consistent correspondences (plausible with ambiguous descriptors -
// see OpenCvFrameAligner, where different stars can look near-
// identical to a generic feature matcher) is worse than no fit at
// all: it stacks a confidently misaligned frame instead of dropping
// it. An absolute floor alone isn't enough - a flood of candidate
// correspondences (common with ORB on a star field: hundreds of
// ratio-test survivors, many of them noise) can hand RANSAC enough
// coincidental agreement to clear a small fixed count. Also require a
// minimum fraction of all correspondences to be inliers, so a weak
// fit buried in noise gets rejected rather than accepted.
constexpr int kMinInliers = 6;
constexpr double kMinInlierRatio = 0.5;
}

void FrameAligner::setReference(const cv::Mat &reference)
{
    mReferenceSize = reference.size();
    cacheReference(reference);
}

bool FrameAligner::align(const cv::Mat &frame, cv::Mat &aligned, FrameAlignerDiagnostics &diagnostics) const
{
    std::vector<cv::Point2f> framePoints, referencePoints;
    if (!findCorrespondences(frame, framePoints, referencePoints, diagnostics)
            || int(framePoints.size()) < kMinCorrespondences)
    {
        diagnostics.correspondences = int(framePoints.size());
        return false;
    }
    diagnostics.correspondences = int(framePoints.size());

    cv::Mat inliers;
    cv::Mat transform = cv::estimateAffinePartial2D(framePoints, referencePoints, inliers, cv::RANSAC);
    diagnostics.inliers = transform.empty() ? 0 : cv::countNonZero(inliers);
    if (transform.empty()
            || diagnostics.inliers < kMinInliers
            || diagnostics.inliers < kMinInlierRatio * framePoints.size())
    {
        return false;
    }

    cv::warpAffine(frame, aligned, transform, mReferenceSize);
    return true;
}
