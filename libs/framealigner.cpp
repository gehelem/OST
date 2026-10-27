#include "framealigner.h"
#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

namespace
{
// estimateAffinePartial2D technically accepts 3, but 3 correspondences
// fit "perfectly" with no inlier left to reject - a handful more
// gives RANSAC something to actually be robust about.
constexpr int kMinCorrespondences = 4;

// Star detection (SEP) and feature matching (ORB) both need a single-
// channel buffer - averaging the 3 channels rather than a weighted
// luminance formula since this only drives geometric correspondence-
// finding (star/feature positions), not anything photometric; order-
// independent (no assumption about which plane is R/G/B) is one less
// thing to get wrong.
cv::Mat toMono(const cv::Mat &frame)
{
    if (frame.channels() == 1)
    {
        return frame;
    }
    cv::Mat mono;
    cv::transform(frame, mono, cv::Matx13f(1.f / 3, 1.f / 3, 1.f / 3));
    return mono;
}

// A handful of solidly-agreeing inliers is enough to trust a fit -
// Gilles: a correspondence pool where only a small fraction survives
// isn't itself a problem, as long as enough of them agree on the same
// transform. An inlier-ratio floor on top of this used to reject
// exactly that (9 inliers out of 20 correspondences - a perfectly
// good fit - failed a 50% ratio requirement by one). SEP's own
// matchTriangles() (sepframealigner.cpp) already keeps the candidate
// pool small and vote-filtered, so it no longer needs this as a
// second line of defense the way it did before that was fixed.
constexpr int kMinInliers = 6;
}

void FrameAligner::setReference(const cv::Mat &reference)
{
    mReferenceSize = reference.size();
    cacheReference(toMono(reference));
}

bool FrameAligner::align(const cv::Mat &frame, cv::Mat &aligned, FrameAlignerDiagnostics &diagnostics) const
{
    std::vector<cv::Point2f> framePoints, referencePoints;
    if (!findCorrespondences(toMono(frame), framePoints, referencePoints, diagnostics)
            || int(framePoints.size()) < kMinCorrespondences)
    {
        diagnostics.correspondences = int(framePoints.size());
        return false;
    }
    diagnostics.correspondences = int(framePoints.size());

    cv::Mat inliers;
    cv::Mat transform = cv::estimateAffinePartial2D(framePoints, referencePoints, inliers, cv::RANSAC);
    diagnostics.inliers = transform.empty() ? 0 : cv::countNonZero(inliers);
    if (transform.empty() || diagnostics.inliers < kMinInliers)
    {
        return false;
    }

    cv::warpAffine(frame, aligned, transform, mReferenceSize);
    return true;
}
