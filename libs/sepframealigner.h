#ifndef SEPFRAMEALIGNER_h_
#define SEPFRAMEALIGNER_h_

#include "framealigner.h"
#include <solverhostclient.h>
#include <memory>

// Finds correspondences via SEP star extraction (via the out-of-process
// ostsolverhost child, same protocol focus/guider/inspector/sequencer/
// navigator/polar use through IndiModule::findStars() - see issue #259)
// plus scale/rotation-invariant triangle matching between the brightest
// stars of each frame - the classic astroalign-style approach. See
// notes/NOTES-backend-stacker-module.md.
class SepFrameAligner : public FrameAligner
{
    public:
        // webroot/label feed SolverHostClient's own log filename -
        // SepFrameAligner has no IndiModule of its own to ask, so the
        // owning StackWorker/Stacker passes its getWebroot()/
        // getModuleName() down through the constructor chain instead.
        SepFrameAligner(QString webroot, QString label);

    protected:
        void cacheReference(const cv::Mat &reference) override;
        bool findCorrespondences(const cv::Mat &frame,
                                  std::vector<cv::Point2f> &framePoints,
                                  std::vector<cv::Point2f> &referencePoints,
                                  FrameAlignerDiagnostics &diagnostics) const override;

    private:
        // Lazily constructed on first use (from whichever thread the
        // align+stack worker actually runs on, not necessarily this
        // object's own construction thread) - mirrors IndiModule's own
        // solverClient() accessor.
        SolverHostClient *solverClient() const;

        // Blocks the calling thread with a local QEventLoop until the
        // async reply arrives, same idea as any synchronous wrapper
        // over a Qt async API - callers here just want a star list
        // back before continuing. Returns the maxStars brightest stars
        // (by flux), brightest first.
        //
        // Unlike IndiModule's own one-shot findStars()/solveField(),
        // the child here is deliberately kept alive across calls
        // (released only in the destructor below) - this runs once per
        // incoming frame during live stacking, and spawning+killing a
        // fresh process for every single frame would be real, avoidable
        // overhead on a path that otherwise just reuses the same
        // already-warm child repeatedly.
        QList<FITSImage::Star> detectStars(const cv::Mat &image, int maxStars) const;

        QString mWebroot;
        QString mLabel;
        mutable std::unique_ptr<SolverHostClient> mSolverClient;

        // Computed once per session by cacheReference() - extracting
        // it again for every incoming frame would be pure waste, the
        // reference never changes within a session.
        QList<FITSImage::Star> mReferenceStars;
};

#endif
