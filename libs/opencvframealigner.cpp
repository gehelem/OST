#include "opencvframealigner.h"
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

void OpenCvFrameAligner::cacheReference(const cv::Mat &reference)
{
    const cv::Mat reference8 = to8Bit(reference);
    cv::Ptr<cv::ORB> orb = cv::ORB::create(500);
    mReferenceKeypoints.clear();
    mReferenceDescriptors.release();
    orb->detectAndCompute(reference8, cv::noArray(), mReferenceKeypoints, mReferenceDescriptors);
}

bool OpenCvFrameAligner::findCorrespondences(const cv::Mat &frame,
        std::vector<cv::Point2f> &framePoints,
        std::vector<cv::Point2f> &referencePoints,
        FrameAlignerDiagnostics &diagnostics) const
{
    diagnostics.referenceFeatures = int(mReferenceKeypoints.size());
    if (mReferenceDescriptors.empty())
    {
        return false;
    }

    const cv::Mat frame8 = to8Bit(frame);
    cv::Ptr<cv::ORB> orb = cv::ORB::create(500);

    std::vector<cv::KeyPoint> frameKeypoints;
    cv::Mat frameDescriptors;
    orb->detectAndCompute(frame8, cv::noArray(), frameKeypoints, frameDescriptors);
    diagnostics.frameFeatures = int(frameKeypoints.size());

    if (frameDescriptors.empty())
    {
        return false;
    }

    cv::BFMatcher matcher(cv::NORM_HAMMING);
    std::vector<std::vector<cv::DMatch>> knnMatches;
    matcher.knnMatch(frameDescriptors, mReferenceDescriptors, knnMatches, 2);

    // Lowe's ratio test: keep a match only when it's clearly better
    // than the runner-up, discarding ambiguous ones instead of feeding
    // every candidate to RANSAC. Star-field descriptors are
    // particularly prone to ambiguity (see the class comment), so this
    // is deliberately tighter than the usual 0.75 default.
    constexpr float kRatio = 0.6f;
    for (const auto &candidates : knnMatches)
    {
        if (candidates.size() < 2)
        {
            continue;
        }
        if (candidates[0].distance < kRatio * candidates[1].distance)
        {
            framePoints.push_back(frameKeypoints[candidates[0].queryIdx].pt);
            referencePoints.push_back(mReferenceKeypoints[candidates[0].trainIdx].pt);
        }
    }

    return !framePoints.empty();
}
