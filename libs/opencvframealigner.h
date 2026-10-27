#ifndef OPENCVFRAMEALIGNER_h_
#define OPENCVFRAMEALIGNER_h_

#include "framealigner.h"

// Finds correspondences via ORB keypoint detection + descriptor
// matching - a general-purpose feature-based approach, no star
// extraction involved. Still produces a full similarity transform
// (translation+rotation+scale) through the shared
// FrameAligner::align().
class OpenCvFrameAligner : public FrameAligner
{
    protected:
        bool findCorrespondences(const cv::Mat &frame, const cv::Mat &reference,
                                  std::vector<cv::Point2f> &framePoints,
                                  std::vector<cv::Point2f> &referencePoints) const override;
};

#endif
