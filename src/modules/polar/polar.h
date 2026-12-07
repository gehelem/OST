#ifndef POLAR_MODULE_h_
#define POLAR_MODULE_h_
#include <indimodule.h>
#include <fileio.h>
#include <solver.h>

#if defined(POLAR_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

#include <QtCore>
#include <QtConcurrent>
#include <QStateMachine>
#include <QFinalState>
#include <QState>
#include <libastro.h>
#include <libnova/julian_day.h>
#include <libnova/sidereal_time.h>


class MODULE_INIT Polar : public IndiModule
{
        Q_OBJECT

    public:
        Polar(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Polar();

    signals:
        void InitDone();
        void AbortDone();
        void Abort();
        void RequestFrameResetDone();
        void FrameResetDone();
        void RequestExposureDone();
        void ExposureDone();
        void FindStarsDone();
        void FindStarsFailed();
        void ComputeDone();
        void ComputeFinalDone();
        void PolarDone();
        void RequestMoveDone();
        void MoveDone();
        void CorrComputeDone();

    protected:
        void onExternalEvent(OST::ExtEvent event) override;

        // Regenerates and republishes the plain (non-overlaid) preview
        // jpeg from the frame already held in _image - called
        // automatically by IndiModule::onStretchModeChanged(), and
        // right after a new blob lands via newBLOB()'s
        // loadImageFromBlob() afterLoad. Does not redraw the
        // polar-error overlay (SMCompute()/SMCorrCompute() own their
        // own redraw, tied to the alignment procedure's state, not
        // just the frame).
        void refreshPreview() override;

    public slots:
        void OnSucessSolve();
        void OnFailSolve();
        void OnSolverLog(QString &text);
    private:
        void updateProperty(INDI::Property property) override;
        void newBLOB(INDI::PropertyBlob pblob);

        /*SwitchProperty* _actions;
        NumberProperty* _commonParams;
        NumberProperty* _calParams;
        NumberProperty* _guideParams;
        NumberProperty* _values;
        NumberProperty* _errors;
        ImageProperty*  _img;
        LightProperty*  _states;*/


        //std::unique_ptr<Image> _image =nullptr;

        double mExposure = 2;
        double mMountDEC;
        double mMountRA;
        bool   mMountPointingWest = false;
        bool   mSlewing = false;
        double mCcdOrientation;
        double mAperture;
        double mFocalLength;
        double mCcdX;
        double mCcdY;
        double mCcdSize;
        double mCcdFov;
        double mPixelSize;
        double mCcdSampling = 206 * 5.2 / 800;
        double mRa0 = 0;
        double mDe0 = 0;
        double mT0 = 0;
        double mRa1 = 0;
        double mDe1 = 0;
        double mT1 = 0;
        double mRa2 = 0;
        double mDe2 = 0;
        double mT2 = 0;
        double mErraz = 0;
        double mErralt = 0;
        double mErrtot = 0;
        int mItt = 0;

        double mObserverLat = 0.0;
        double mObserverLon = 0.0;

        double mRefAz  = 0.0;   // Az/Alt of the 3rd calibration image (correction reference)
        double mRefAlt = 0.0;

        QImage mLastRawImage;

        QString mCamera  = "CCD Simulator";
        QString mMount  = "Telescope Simulator";
        QStateMachine mMachine;

        // _solver and mAnalysisImage are inherited from IndiModule (issue
        // #277) - SMFindStars() uses solveField(), OnSucessSolve() reads
        // them.
        double square(double value)
        {
            return value * value;
        }

        QPointF solverToAzAlt(double ra_j2000_deg, double dec_j2000_deg, double jd);
        void syncMount(double ra_j2000_deg, double dec_j2000_deg);
        void drawErrorOverlay(QImage &img, double erraz, double erralt, double errtot, double orientation);
        void buildStateMachine(void);
        void SMInit();
        void SMRequestExposure();
        void SMFindStars();
        void SMCompute();
        void SMComputeFinal();
        void SMCorrCompute();
        void SMRequestFrameReset();
        void SMRequestMove();
        void SMAbort();
        void resetActionButtons();
};

extern "C" MODULE_INIT Polar *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
