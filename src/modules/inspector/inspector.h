#ifndef INSPECTOR_MODULE_h_
#define INSPECTOR_MODULE_h_
#include <indimodule.h>
#include <fileio.h>
#include <solver.h>
#include <QPainter>
#include <opencv2/core.hpp>
#include <vector>

#if defined(INSPECTOR_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

// Image analysis module. Independent, non-exclusive analyses can be run on
// each captured (or reloaded) frame, selected by the "inspector" / "collimator"
// / "sharpness" toggle actions:
//  - inspector : StellarSolver on a focused frame -> HFR / shape / corners maps
//                (tilt, field curvature, aberrations)
//  - collimator: OpenCV on a defocused frame -> per-donut deformation vectors,
//                collimation vector C by field-convergence fit, per-screw
//                corrections (cf. collimator-spec.md)
//  - sharpness : generic, star-independent focus-quality metric (Laplacian
//                variance) -- usable on starless frames (Moon, planets).
//                Relative to the scene, not an absolute measure: meaningful
//                only when comparing frames of the same target/exposure.
class MODULE_INIT Inspector : public IndiModule
{
        Q_OBJECT

    public:
        Inspector(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Inspector();
        void onNewDevice      (INDI::BaseDevice dp) override     {} ;
        void onRemoveDevice   (INDI::BaseDevice dp) override     {} ;
        void onNewProperty    (INDI::Property property) override {} ;
        void onRemoveProperty (INDI::Property property) override {} ;
        void onUpdateProperty (INDI::Property property) override;

    signals:
        void FrameResetDone();
        void FindStarsDone();
        void cameraAlert();
        void Abort();
        void newImage();

    public slots:
        void OnSucessSEP();
        void OnNewImage();

    protected:
        void onExternalEvent(OST::ExtEvent event) override;

        // Only the plain raw-image preview is redrawn immediately (see
        // IndiModule::onStretchModeChanged()) - the HFR/shape/corners/
        // collimation maps depend on the SEP solver's own (asynchronous)
        // results and just pick up the new stretch mode on the next
        // frame via newBLOB().
        void refreshPreview() override;

    private:
        void newBLOB(INDI::PropertyBlob pblob);

        void initIndi(void);
        void Shoot(void);
        // success=false skips the final Ok/"shot finished" signaling -
        // the caller already set its own Error state right before
        // calling this on a failure path, and finishSingle() used to
        // unconditionally stomp it with a false "shot finished" right
        // after (issue #276, found while testing the capture watchdog
        // against a nonexistent device: the error never reached the
        // frontend because of this).
        void finishSingle(bool success = true);

        // inspector analysis (focused frame, StellarSolver) -- see OnSucessSEP()
        void runInspection(void);

        // collimator analysis (defocused frame, OpenCV). For every donut in the
        // frame, compute a local deformation vector, then fit the linear field
        // D(P) = C - k*P across all of them. C (the collimation vector) feeds
        // the per-screw corrections. cf. collimator-spec.md.
        void analyzeFrame(void);

        // sharpness analysis (any frame, OpenCV Laplacian variance). No star
        // or donut detection involved -- see runInspection()/analyzeFrame()
        // for the alternatives this complements.
        void computeSharpness(void);

        void drawStarOverlay(QPainter &painter, const std::vector<cv::Point> &contour,
                             const cv::Point2d &center, const cv::Point2d &deform, double scale,
                             double sx, double sy);
        void drawConvergenceOverlay(QPainter &painter, double cx0, double cy0, double convX, double convY,
                                    bool hasConvergence, double scale, double sx, double sy);
        void publishCollimationImages(const QSharedPointer<fileio> &img, const QImage &overlay);

        // focuser helpers (manual defocus for the collimation workflow).
        // goHome/goIntra/goExtra return true when a move command was actually
        // sent to the focuser, so the caller can keep the action button pressed
        // until ABS_FOCUS_POSITION settles (see onUpdateProperty()).
        void setHome(void);
        bool goHome(void);
        bool goIntra(void);
        bool goExtra(void);
        bool hasFocuser(void);

        // Reset an image element to a blank URL so the frontend stops showing it.
        void blankImage(const QString &prop);

        Solver _solver;
        FITSImage::Statistic stats;

        // Snapshot of the frame being analyzed by StellarSolver, taken by
        // runInspection() right before starting the (asynchronous) solve
        // and used throughout OnSucessSEP() - not _image, which newBLOB()
        // may have already reassigned to the next frame by the time the
        // solver's successSEP signal actually fires.
        QSharedPointer<fileio> mAnalysisImage;

        QString mState = "idle";
        // Previous frame's analysis selection, to detect a mid-loop change and
        // blank the images of an analysis that has just been switched off.
        bool mPrevInspect = false;
        bool mPrevCollim = false;
        // Focuser "home" position, set explicitly by the user via "Set home".
        // Not read at start-up (see setHome()).
        bool mHomeDefined = false;
        double mHomePosition = 0;
        // "gohome" / "gointra" / "goextra" while a focuser move it triggered is
        // still running; empty otherwise. The button stays pressed until
        // ABS_FOCUS_POSITION leaves the BUSY state.
        QString mFocuserButton;
        double upperLeftHFR;
        double lowerLeftHFR;
        double upperRightHFR;
        double lowerRightHFR;
};

extern "C" MODULE_INIT Inspector *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
