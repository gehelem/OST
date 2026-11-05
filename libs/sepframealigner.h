#ifndef SEPFRAMEALIGNER_h_
#define SEPFRAMEALIGNER_h_

#include "framealigner.h"
#include <solver.h>

// Finds correspondences via SEP star extraction (same Solver class
// focus/guider/inspector/sequencer already use for centroids) plus
// scale/rotation-invariant triangle matching between the brightest
// stars of each frame - the classic astroalign-style approach. See
// notes/NOTES-backend-stacker-module.md.
class SepFrameAligner : public FrameAligner
{
    protected:
        void cacheReference(const cv::Mat &reference) override;
        bool findCorrespondences(const cv::Mat &frame,
                                  std::vector<cv::Point2f> &framePoints,
                                  std::vector<cv::Point2f> &referencePoints,
                                  FrameAlignerDiagnostics &diagnostics) const override;

    private:
        // FindStars() is async (result via the successSEP signal) -
        // this blocks the calling thread with a local QEventLoop
        // instead of wiring up a persistent slot, since callers here
        // just want a star list back before continuing. Returns the
        // maxStars brightest stars (by flux), brightest first.
        QList<FITSImage::Star> detectStars(const cv::Mat &image, int maxStars) const;

        // Computed once per session by cacheReference() - extracting
        // it again for every incoming frame would be pure waste, the
        // reference never changes within a session.
        QList<FITSImage::Star> mReferenceStars;
};

#endif
