#ifndef NAVIGATOR_MODULE_h_
#define NAVIGATOR_MODULE_h_
#include <indimodule.h>
#include <fileio.h>
#include <solver.h>

#include <libastro.h>
#include <libnova/julian_day.h>

#define PI 3.14159265

#if defined(NAVIGATOR_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

class MODULE_INIT Navigator : public IndiModule
{
        Q_OBJECT

    public:
        Navigator(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Navigator();
        void onNewDevice      (INDI::BaseDevice dp) override     {} ;
        void onRemoveDevice   (INDI::BaseDevice dp) override     {} ;
        void onNewProperty    (INDI::Property property) override;
        void onRemoveProperty (INDI::Property property) override {} ;
        void onUpdateProperty (INDI::Property property);

    signals:

        void cameraAlert();
        void newImage();
    public slots:
        void OnSucessSolve();
        void OnFailSolve();
        void OnSolverLog(QString text);
        void OnNewImage();
        void OnSlewTimeout();
    protected:
        void onExternalEvent(OST::ExtEvent event) override;

        // Regenerates and republishes the preview jpeg from the frame
        // already held in _image - called automatically by
        // IndiModule::onStretchModeChanged(), and right after a new
        // blob lands via newBLOB()'s loadImageFromBlob() afterLoad.
        void refreshPreview() override;

    private:
        void newBLOB(INDI::PropertyBlob pblob);

        void initIndi(void);

        void Shoot();
        // Sends FILTER_SLOT and returns true if a switch was actually
        // needed (Shoot() must wait for it - see onUpdateProperty()'s own
        // FILTER_SLOT/mWaitingFilter handling) - false means Shoot() can
        // go straight to doCapture() (no filter wheel assigned, no filter
        // selected, or already on the right slot).
        bool switchFilterIfNeeded();
        void doCapture();
        void SMAlert();
        void updateSearchList(void);
        void slewToSelection(void);
        // Resets every action button (actions' gototarget/gotosimple/
        // abortnavigator and planneractions' addtoplanner) regardless of
        // which one was actually pressed.
        void resetGotoButtons(void);
        void convertSelection(void);
        void correctOffset(double solvedRA, double solvedDEC);
        bool checkCentering(double solvedRA, double solvedDEC, double targetRA, double targetDEC);
        void syncMountIfNeeded(double solvedRA, double solvedDEC);

        // Issue #297 - loads a FITS file picked via fileselect.name and
        // turns its sky position into the normal target (same slot
        // convertSelection() already fills for a manually entered target
        // or a catalog pick) - reads an existing WCS straight from the
        // header if the file was already solved, otherwise solves it with
        // whatever position/scale hints its own header provides (falling
        // back to a blind solve if it has none). mState == "resolvingfile"
        // while a solve is in flight - OnSucessSolve()/OnFailSolve() branch
        // on it to apply the result here instead of running the live
        // centering logic.
        void loadFileForCentering(const QString &path);
        void applyFileTarget(const QString &name, double raHours, double decDeg);

        // Issue #297 - publishes the loaded file as a sensor-image overlay
        // in the planetarium, exactly like a freshly captured+solved live
        // frame (same "image" property templates/navigator.js's own
        // subscriber already reads for that), then hands its position to
        // applyFileTarget() above - called once the file's position is
        // known, whichever of loadFileForCentering()'s two paths got there
        // (an existing WCS, or a fresh solve via OnSucessSolve()).
        void finishFileResolution(const QString &name, const FITSImage::Solution &solution);

        // Rebuilds filter.index's LOV from the filter wheel's FILTER_NAME -
        // see sequencer.cpp's own refreshFilterLov() for the reasoning
        // behind clearing first and re-reading on both newProperty() and
        // updateProperty() (late/placeholder FILTER_NAME definitions).
        void refreshFilterLov();


        QString mState = "idle";

        // _solver and mAnalysisImage are inherited from IndiModule (issue
        // #277) - OnNewImage() uses solveField(), OnSucessSolve() reads
        // them.

        /**
         * @brief Add current target to planner
         */
        void addTargeToPlanner();


        // Centering iteration parameters
        int mMaxIterations;
        int mCurrentIteration;
        double mToleranceArcsec;
        double mTargetRA;
        double mTargetDEC;
        double mTargetRAnow;
        double mTargetDECnow;
        bool mWaitingSlew;
        bool mWaitingFilter;

        // Bounded retry on a failed solve (capture/solve hiccup - clouds,
        // plane, too few stars) rather than aborting the whole operation
        // on the very first one. Reset alongside mCurrentIteration at the
        // start of a new goto/abort.
        int mSolveRetryCount = 0;

        // Safety net for a slew that never reports done (stuck mount,
        // dropped connection) - mWaitingSlew otherwise only ever clears on
        // a property state change from the mount, so it would hang
        // forever. Started when a slew begins, stopped on normal
        // completion.
        QTimer *mSlewTimeoutTimer = nullptr;

        // Issue #297 - set while loadFileForCentering() is waiting on an
        // async solve of a loaded file (mState == "resolvingfile"); read
        // back by OnSucessSolve() once it fires, to name the resulting
        // target.
        QString mFileTargetName;


};

extern "C" MODULE_INIT Navigator *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
