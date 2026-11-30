#ifndef FOCUS_MODULE_h_
#define FOCUS_MODULE_h_
#include <indimodule.h>
#include <fileio.h>
#include <solver.h>
#include <imagequality.h>
#include <QScxmlStateMachine>

#if defined(FOCUS_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

#include <QStateMachine>


class MODULE_INIT Focus : public IndiModule
{
        Q_OBJECT

    public:
        Focus(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Focus();
        void onNewDevice      (INDI::BaseDevice dp) override     {} ;
        void onRemoveDevice   (INDI::BaseDevice dp) override     {} ;
        void onNewProperty    (INDI::Property property) override {} ;
        void onRemoveProperty (INDI::Property property) override {} ;
        void onUpdateProperty (INDI::Property property) override {} ;

    signals:
        void cameraAlert();
        void abort();
    public slots:
        void OnSucessSEP();
        // "Loop" action's own StellarSolver completion, separate from
        // OnSucessSEP() (the autofocus state machine's) - see startLoop().
        void OnLoopSucessSEP();
    protected:
        void onExternalEvent(OST::ExtEvent event) override;

        // Redraws and republishes the preview jpeg (ROI overlay) from
        // the frame already held in _image - called automatically by
        // IndiModule::onStretchModeChanged(), and right after a new
        // blob lands via newBLOB()'s loadImageFromBlob() afterLoad.
        void refreshPreview() override;
    private:
        void updateProperty(INDI::Property p) override;
        void newBLOB(INDI::PropertyBlob pblob);

        // "Loop" action: continuous measure-only monitoring, independent of
        // the SCXML autofocus sweep (no focuser move of its own - the user
        // is expected to move it by hand while watching the chart). Runs
        // until "abortfocus". Plots on the same "values" chart as the
        // autofocus V-curve, but against an incrementing frame index
        // (_loopIndex) rather than a real focuser position.
        void startLoop();
        void requestLoopExposure();
        void measureLoopFrame();
        void onLoopFrameMeasured(double quality);

        void SMRequestFrameReset();
        void SMRequestBacklash();
        void SMRequestGotoStart();
        void SMRequestExposure();
        void SMFindStars();
        Parameters buildStarDetectionParameters();
        void SMCompute();
        void SMRequestGotoNext();

        void SMRequestBacklashBest();
        void SMRequestGotoBest();
        void SMRequestExposureBest();
        void SMComputeResult();
        void SMInitLoopFrame();
        void SMComputeLoopFrame();
        void SMFocusDone();


        void SMAlert();
        //void SMLoadblob(IBLOB *bp);
        void SMLoadblob();
        void SMAbort();
        void setupMachineConnections();
        void startCoarse(bool backlashDownPhase = false);

        // "Backlash estimation" action (issue #293): runs the same sweep
        // twice over the identical absolute position range, once from
        // below (up) and once from above (down) - see _sweepDirection -
        // and compares the two resulting _bestposfit values. The gap
        // between them is the real mechanical backlash, measured rather
        // than taken from the configured "backlash" overshoot parameter.
        // Repeated over several passes (focusmechanics.backlashpasses),
        // it also shows whether that gap is stable or not.
        void startBacklashEstimation();
        // Chained from SMFocusDone() - decides what the sweep that just
        // finished means (up result, down result + pass done, or the
        // whole diagnostic done) and either starts the next sweep or
        // reports the final summary.
        void onBacklashSweepDone();
        // Safe to call from any thread (INDI client callbacks run on their
        // own socket thread): pMachine is only ever touched on the main
        // thread, this defers the submit there.
        void postSmEvent(const QString &name);


        bool    _newblob;

        int    _startpos = 30000;
        int    _backlash = 100;
        int    _iterations = 3;
        // +1 for a normal (ascending) sweep, -1 for the Backlash
        // estimation diagnostic's "down" sweep - see startCoarse()'s
        // backlashDownPhase argument. Threaded through every position
        // computation that used to assume ascending-only (SMRequestBacklash,
        // SMRequestGotoNext, SMCompute, SMRequestGotoBest, SMRequestBacklashBest).
        int    _sweepDirection = 1;
        // Backlash estimation diagnostic state (issue #293) - see
        // startBacklashEstimation()/onBacklashSweepDone(). _backlashBaseStartPos
        // is the up sweep's own _startpos, kept so the down sweep of the
        // same pass covers the identical absolute range in reverse.
        bool   _backlashEstimationRunning = false;
        // SMAbort() is connected to Final_1's onEntry, reached both by a
        // real abort/error AND by ComputeResult's own normal success
        // transition - set by SMFocusDone() right before it returns (on
        // either of its branches) so SMAbort() can tell the two apart and
        // skip its cleanup on the normal path, where SMFocusDone() (or the
        // onBacklashSweepDone() it defers to) already owns it.
        bool   _normalFocusEnd = false;
        int    _backlashPass = 0;
        int    _backlashPasses = 1;
        bool   _backlashDownPhase = false;
        int    _backlashBaseStartPos = 0;
        double _backlashUpResult = 0;
        QList<double> _backlashGaps;
        int    _steps = 3000;
        int    _loopIterations = 2;
        int    _loopIteration;
        QList<int> _zoneLoopIteration;
        double _loopHFRavg;
        // Per-sub-exposure HFR values at the current focuser position (one
        // entry per SMComputeLoopFrame() call, cleared by SMInitLoopFrame())
        // - _loopHFRavg above is their running mean; this is what lets
        // SMCompute() turn that into a real inter-exposure standard
        // deviation for "values.imgHFRdev" instead of reusing the last
        // sub-exposure's own intra-image star HFR deviation (a different,
        // smaller-scope statistic that doesn't describe the same average).
        std::vector<double> _loopSamples;
        int mZoning = 2;
        QList<double> _zoneloopHFRavg;

        int    _iteration;
        double _bestpos;
        double _bestposfit;
        QList<double> _zoneBestposfit;
        double _besthfr;
        double _khi;
        double _r2;
        double  _focuserPosition;
        QScxmlStateMachine *pMachine;

        std::vector<double> _posvector;
        std::vector<double> _hfdvector;
        std::vector<double> _coefficients;

        QList<std::vector<double>> _zonePosvector;
        QList<std::vector<double>> _zoneHfdvector;
        QList<std::vector<double>> _zoneCoefficients;

        // _solver and mAnalysisImage are inherited from IndiModule (issue
        // #277) - SMFindStars()/measureLoopFrame() use findStars(), their
        // OnSucessSEP()/OnLoopSucessSEP() handlers read mAnalysisImage.

        // Set by SMFindStars() when "parameters.usesharpness" is on, as the
        // star-independent alternative to _solver.HFRavg (see imagequality.h).
        // Inverse of the Laplacian variance, so it keeps the same "lower is
        // better" convention as HFR - every comparison/parabola-minimum fit
        // below (SMCompute, SMRequestGotoBest, ...) stays meaningful without
        // caring which metric actually produced the value.
        double _sharpnessQuality = 99;

        // "Loop" action's own state (see startLoop() et al.) - deliberately
        // separate from the autofocus state machine's own _iteration/
        // _loopIteration counters.
        bool _loopRunning = false;
        int _loopIndex = 0;


};

extern "C" MODULE_INIT Focus *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
