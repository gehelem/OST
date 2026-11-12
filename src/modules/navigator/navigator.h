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
        void OnSolverLog(QString text);
        void OnNewImage();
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
        void convertSelection(void);
        void correctOffset(double solvedRA, double solvedDEC);
        bool checkCentering(double solvedRA, double solvedDEC, double targetRA, double targetDEC);
        void syncMountIfNeeded(double solvedRA, double solvedDEC);

        // Rebuilds filter.index's LOV from the filter wheel's FILTER_NAME -
        // see sequencer.cpp's own refreshFilterLov() for the reasoning
        // behind clearing first and re-reading on both newProperty() and
        // updateProperty() (late/placeholder FILTER_NAME definitions).
        void refreshFilterLov();


        QString mState = "idle";

        StellarSolver stellarSolver;
        QList<FITSImage::Star> stars;

        // Snapshot of the frame handed to stellarSolver.loadNewImageBuffer(),
        // kept alive until the matching ready (OnSucessSolve) callback -
        // _image itself may already have been reassigned to the next frame
        // by then, see IndiModule::currentImage().
        QSharedPointer<fileio> mAnalysisImage;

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


};

extern "C" MODULE_INIT Navigator *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
