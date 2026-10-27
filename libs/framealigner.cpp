#include "framealigner.h"
#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>

namespace
{
// estimateAffinePartial2D technically accepts 3, but 3 correspondences
// fit "perfectly" with no inlier left to reject - a handful more
// gives RANSAC something to actually be robust about.
constexpr size_t kMinCorrespondences = 4;
}

bool FrameAligner::align(const cv::Mat &frame, const cv::Mat &reference, cv::Mat &aligned) const
{
    std::vector<cv::Point2f> framePoints, referencePoints;
    if (!findCorrespondences(frame, reference, framePoints, referencePoints)
            || framePoints.size() < kMinCorrespondences)
    {
        return false;
    }

    cv::Mat inliers;
    cv::Mat transform = cv::estimateAffinePartial2D(framePoints, referencePoints, inliers, cv::RANSAC);
    if (transform.empty())
    {
        return false;
    }

    cv::warpAffine(frame, aligned, transform, reference.size());
    return true;
}
