#include "opencvframealigner.h"
#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>

namespace
{

// ORB needs 8-bit input - our frames are linear CV_32F.
cv::Mat to8Bit(const cv::Mat &image)
{
    cv::Mat normalized;
    cv::normalize(image, normalized, 0, 255, cv::NORM_MINMAX, CV_8U);
    return normalized;
}

}

bool OpenCvFrameAligner::findCorrespondences(const cv::Mat &frame, const cv::Mat &reference,
        std::vector<cv::Point2f> &framePoints,
        std::vector<cv::Point2f> &referencePoints) const
{
    const cv::Mat frame8 = to8Bit(frame);
    const cv::Mat reference8 = to8Bit(reference);

    cv::Ptr<cv::ORB> orb = cv::ORB::create(500);

    std::vector<cv::KeyPoint> frameKeypoints, referenceKeypoints;
    cv::Mat frameDescriptors, referenceDescriptors;
    orb->detectAndCompute(frame8, cv::noArray(), frameKeypoints, frameDescriptors);
    orb->detectAndCompute(reference8, cv::noArray(), referenceKeypoints, referenceDescriptors);

    if (frameDescriptors.empty() || referenceDescriptors.empty())
    {
        return false;
    }

    cv::BFMatcher matcher(cv::NORM_HAMMING);
    std::vector<std::vector<cv::DMatch>> knnMatches;
    matcher.knnMatch(frameDescriptors, referenceDescriptors, knnMatches, 2);

    // Lowe's ratio test: keep a match only when it's clearly better
    // than the runner-up, discarding ambiguous ones instead of feeding
    // every candidate to RANSAC.
    constexpr float kRatio = 0.75f;
    for (const auto &candidates : knnMatches)
    {
        if (candidates.size() < 2)
        {
            continue;
        }
        if (candidates[0].distance < kRatio * candidates[1].distance)
        {
            framePoints.push_back(frameKeypoints[candidates[0].queryIdx].pt);
            referencePoints.push_back(referenceKeypoints[candidates[0].trainIdx].pt);
        }
    }

    return !framePoints.empty();
}
