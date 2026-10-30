#ifndef OPENCVFRAMEALIGNER_h_
#define OPENCVFRAMEALIGNER_h_

#include "framealigner.h"
#include <opencv2/features2d.hpp>

// Finds correspondences via ORB keypoint detection + descriptor
// matching - a general-purpose feature-based approach, no star
// extraction involved. Still produces a full similarity transform
// (translation+rotation+scale) through the shared
// FrameAligner::align().
//
// Note: ORB/BRIEF-style descriptors describe a keypoint's local image
// patch - on a bare star field, most stars look like near-identical
// small round blobs, so descriptors for different stars can be barely
// distinguishable from each other. This backend is a better fit for
// frames with real extended structure (nebulosity, galaxies, terrain)
// than for point-source-only star fields, where SepFrameAligner's
// triangle matching is the more reliable choice.
// FrameAligner::align()'s minimum-inlier check guards against
// confidently accepting a wrong fit built from such ambiguous
// matches, but can't turn weak correspondences into good ones.
class OpenCvFrameAligner : public FrameAligner
{
    protected:
        void cacheReference(const cv::Mat &reference) override;
        bool findCorrespondences(const cv::Mat &frame,
                                  std::vector<cv::Point2f> &framePoints,
                                  std::vector<cv::Point2f> &referencePoints,
                                  FrameAlignerDiagnostics &diagnostics) const override;

    private:
        // Computed once per session by cacheReference().
        std::vector<cv::KeyPoint> mReferenceKeypoints;
        cv::Mat mReferenceDescriptors;
};

#endif
