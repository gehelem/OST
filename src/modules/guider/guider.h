#ifndef GUIDER_MODULE_h_
#define GUIDER_MODULE_h_
#include <indimodule.h>
#include <fileio.h>
#include <phd2guidelog.h>
#include <phd2loganalyzer.h>
#include <ostguidelog.h>
#include <ostguidelogadvisor.h>
#include "startracker.h"

#if defined(GUIDER_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

#include <QtCore>
#include <QtConcurrent>
#include <QStateMachine>
#include <QFinalState>
#include <QState>


class MODULE_INIT Guider  : public IndiModule
{
        Q_OBJECT

    public:
        Guider (QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Guider();
        void onNewDevice      (INDI::BaseDevice dp) override     {} ;
        void onRemoveDevice   (INDI::BaseDevice dp) override     {} ;
        void onNewProperty    (INDI::Property property) override {} ;
        void onRemoveProperty (INDI::Property property) override {} ;
        void onUpdateProperty (INDI::Property property) override;

    signals:
        void InitDone();
        void InitCalDone();
        void InitGuideDone();
        void AbortDone();
        void Abort();
        void RequestFrameResetDone();
        void FrameResetDone();
        void RequestExposureDone();
        void ExposureDone();
        void FindStarsDone();
        void RequestPulsesDone();
        void PulsesDone();
        void ComputeFirstDone();
        void ComputeCalDone();
        void ComputeGuideDone();
        void CalibrationDone();
        void DitherNow();


    public slots:
        /// @brief Called when solver completes star extraction from image
        void OnSucessSEP();

        // Mount-sharing (issue #368): passive telemetry from every attached
        // sequencer (its own progress.exposure/livesequence.exposure, see
        // mAttachedSequencers below), and the crash/unload safety net for
        // one that disappeared without deregistering.
        void onOtherModuleEvent(OST::EvType ev, QString mod, QString prp, QString elt, QVariant data,
                                 int line) override;
        void onInterModuleRequestFailed(const QString &pTargetModule, OST::ExtEvent pEvent) override;
    protected:
        void onExternalEvent(OST::ExtEvent event) override;

        // Redraws and republishes the preview jpeg (star circles
        // overlay) from the frame/solver results already held - called
        // automatically by IndiModule::onStretchModeChanged(), and at
        // the end of OnSucessSEP() once solving completes.
        void refreshPreview() override;
    private:
        // ==================== INDI Integration ====================
        void newBLOB(INDI::PropertyBlob pblob);          ///< Handle incoming CCD images

        // ==================== Image Processing ====================
        // _solver and mAnalysisImage are inherited from IndiModule (issue
        // #277) - SMFindStars() uses findStars(), OnSucessSEP() reads them.
        QList<FITSImage::Star> mStarsFirst;  ///< fixed reference star field (also the green overlay)
        QList<FITSImage::Star> mPrevStars;  ///< previous calibration frame (for the per-pulse increment)
        int mConsecutiveMatchFail = 0;      ///< consecutive lost-correlation frames during guiding

        QTimer mWatchdog;                   ///< aborts if an INDI callback never comes back
        bool mExpectingFrame = false;       ///< true between an exposure request and its BLOB

        // PI controller integral accumulators (pixels), reset at guide start / dither
        double mIntRA = 0;
        double mIntDE = 0;
        bool   mIntRAsat = false;           ///< RA pulse saturated last frame -> freeze the RA integrator
        bool   mIntDEsat = false;
        double mDecHistory = 0;             ///< DEC low-pass filtered error (decguidealgo/hysteresis), reset at guide start

        // ==================== Current Guiding Pulses (ms) ====================
        int mPulseN = 0;  ///< Pulse to send North (positive DEC)
        int mPulseS = 0;  ///< Pulse to send South (negative DEC)
        int mPulseE = 0;  ///< Pulse to send East (positive RA, compensated for DEC)
        int mPulseW = 0;  ///< Pulse to send West (negative RA, compensated for DEC)

        // ==================== DEC Backlash Compensation State ====================
        int    mLastDecDir            = 0;     ///< Direction of the last DEC pulse actually sent: -1 South, +1 North, 0 none yet
        bool   mDecBacklashLearning   = false;  ///< True while waiting to measure the effect of a reversal pulse
        int    mDecBacklashDir        = 0;      ///< Direction of the pending reversal pulse being learned from
        double mDecBacklashCorrection = 0;      ///< Correction-only portion (ms, before backlash was added) of that pulse
        double mDecBacklashLastDriftDE = 0;     ///< DEC drift (px) measured just before that pulse was sent

        // ==================== Calibration Results (ms per pixel) ====================
        double mCalPulseRA = 0;    ///< RA rate used for guiding (drift-cancelled, West-East combination)
        double mCalPulseDEC = 0;   ///< DEC rate used for guiding (North-South combination)
        double mCalPulseN = 300;   ///< raw per-direction rate, diagnostic only (still carries background drift)
        double mCalPulseS = 300;
        double mCalPulseE = 300;
        double mCalPulseW = 300;
        double mCalPassMean[4][2] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}}; ///< mean (ref-cur) increment per pass: 0=W 1=E 2=N 3=S

        // ==================== Calibration State Machine Variables ====================
        int mCalState = 0;      ///< Calibration phase counter (0-2)
        int mCalStep = 0;       ///< Current calibration pulse direction (0-7 for 4 directions × 2 iterations)
        int mCalRetry = 0;      ///< consecutive calibration attempts rejected for poor quality
        bool mPulseRAfinished = true;   ///< Flag: RA pulse completed on mount
        bool mPulseDECfinished = true;  ///< Flag: DEC pulse completed on mount
        bool mDoDither = false;         ///< Flag: dither requested, apply on next ComputeGuide
        bool mFirstGuideFrame = false;  ///< first frame of a guiding session: measure, don't correct
        bool mCalAwaitingKick = false;  ///< Flag: last pulse was a DEC backlash kick, discard its measurement

        // ==================== Drift Measurements (pixels) ====================
        double mDxFirst = 0;    ///< Drift X from first reference frame
        double mDyFirst = 0;    ///< Drift Y from first reference frame
        double mDxPrev = 0;     ///< Drift X from previous frame (used for current pulse calculation)
        double mDyPrev = 0;     ///< Drift Y from previous frame

        // ==================== Telescope/Mount Information ====================
        double mMountDEC;                   ///< Current mount DEC (degrees, for cos() compensation)
        double mMountRA;                    ///< Current mount RA (degrees)
        bool mMountPointingWest = false;    ///< True if pier side = West (affects CCD orientation)
        bool mCalMountPointingWest = false; ///< Pier side at time of calibration
        double mCalCcdOrientation = 0;      ///< CCD orientation (radians) from calibration
        double mCalMountDEC = 0;            ///< Mount DEC at calibration time (for compensation)
        int mItt = 0;  ///< Iteration counter

        // ==================== PHD2-format GuideLog ====================
        // Written to getWebroot() (next to the JPEG preview) so it can be
        // opened directly in PHD Log Viewer. One "Guiding Begins ... Guiding
        // Ends" block per guiding run.
        PHD2GuideLog mGuideLog;
        void   openGuideLog();                          ///< create the file + PHD2 header (from SMInitGuide)
        void   writeGuideLogRow(double driftRA, double driftDE, double driftRAeff, double driftDEeff,
                                 int revRA, int revDE);  ///< from SMComputeGuide, after pulses are decided
        void   closeGuideLog();                          ///< "Guiding Ends" / "Log closed" + close (from SMAbort)
        void   runLogAnalysis();                         ///< read the (possibly still-open) guide log and logInfo the stats

        // ==================== OST-native session log (JSON Lines, opt-in) ====================
        // Richer companion to mGuideLog (see ostguidelog.h): opened at session start
        // (covers calibration too, unlike the PHD2-format log), closed either at
        // SMAbort or, for a standalone calibration run, right after it completes.
        OSTGuideLog mSessionLog;
        bool mSessionLogCalibrateOnly = false;  ///< true while a "calibrate"-only session is running (no guide chained after it)
        void openSessionLog();                  ///< no-op if sessionlog/enable is off (from the calibrate/guide action handlers)
        void closeSessionLog();                 ///< from SMAbort, or from mSMCalibration finishing a standalone calibration
        void logSessionParams();                ///< full dump of every hasProfile property, written right after open

        // ==================== State Machines (3 phases: Init → Calibration → Guiding) ====================
        QStateMachine mSMInit;          ///< State machine: Connection and star reference detection
        QStateMachine mSMCalibration;   ///< State machine: Calibration (measure pulse offsets)
        QStateMachine mSMGuide;         ///< State machine: Continuous guiding loop

        // ==================== Calibration Data Collection (for polynomial fitting) ====================
        std::vector<double> mDxvector;     ///< X drifts during calibration (for rate + orientation calc)
        std::vector<double> mDyvector;     ///< Y drifts during calibration

        // ==================== RMS Tracking (for statistics) ====================
        std::vector<double> mDRAvector;    ///< RMS history of RA drifts (bounded by rmsOver parameter from guideParams)
        std::vector<double> mDDEvector;    ///< RMS history of DEC drifts (bounded by rmsOver parameter from guideParams)

        // ==================== Mount sharing (multi-sequencer coordination, issue #368) ====================
        // One entry per Sequencer currently registered via mountlink.registersequencer,
        // keyed by its module name. Populated/tracked purely from events this module
        // already receives - no polling, no extra round trip to the Sequencer.
        struct AttachedSequencerState
        {
            double shotDurationSeconds = 0;   ///< current line's planned exposure (livesequence.exposure)
            double shotProgressPercent = 0;   ///< current exposure progress, 0-100 (progress.exposure)
            bool   holding = false;           ///< true once this sequencer acked holdrequested via mountlink.sequencerholding
            bool   holdSent = false;          ///< true once mountlink.holdrequested was already sent for the pending action
            int    framesSinceRequest = 0;    ///< this sequencer's own shots started since the pending action began (permissive cap)
            double remainingSeconds() const
            {
                return shotDurationSeconds * (1.0 - shotProgressPercent / 100.0);
            }
        };
        QMap<QString, AttachedSequencerState> mAttachedSequencers;

        // Arbitration for the one mount-disturbing action currently pending
        // (dither/recalibration/guide-suspend), if any - see requestMountAction().
        enum class MountAction { Dither, Recalibrate, SuspendForFocus };
        bool          mMountActionPending = false;
        MountAction   mPendingMountAction = MountAction::Dither;
        QElapsedTimer mPendingActionElapsed;   ///< running since requestMountAction() started the pending action
        QElapsedTimer mAllHoldSentElapsed;     ///< running since every attached sequencer got holdrequested=true (grace period base)
        bool          mAllHoldSent = false;

        void requestMountAction(MountAction action, const QString &requester);  ///< arbitrate, then perform the action
        void evaluateMountArbitration();               ///< re-checked on every telemetry update and every hold ack
        void performPendingMountAction();              ///< do the actual dither/recalibration/suspend, then release everyone
        void startGuiding();                            ///< shared by actions.guide and the post-recalibration restart below

        // ==================== Private Methods ====================

        /// @brief Helper: compute v²
        inline double square(double value)
        {
            return value * value;
        }

        /// @brief Build the star-tracker tuning from the live guideParams.
        startracker::Params trackParams();

        void armWatchdog();     ///< start the hardware-response timeout (no-op if guideParams/watchdog == 0)
        void disarmWatchdog();  ///< the awaited callback arrived

        // ==================== State Machine Builders ====================
        void buildInitStateMachines(void);          ///< Build mSMInit state machine
        void buildCalStateMachines(void);           ///< Build mSMCalibration state machine
        void buildGuideStateMachines(void);         ///< Build mSMGuide state machine

        // ==================== State Machine Handlers ====================
        // INITIALIZATION PHASE
        void SMInitInit(void);          ///< Connect INDI devices, reset CCD, get mount position
        void SMRequestFrameReset(void); ///< Request CCD frame reset
        void SMRequestExposure(void);   ///< Request exposure from camera
        void SMFindStars(void);         ///< Detect stars in image (via Solver)
        void SMComputeFirst(void);      ///< Build reference triangle indices from first image

        void setActionRunning(const QString &running); ///< clear all action bools, light `running` (blindpec pattern)

        // CALIBRATION PHASE
        void SMInitCal(void);           ///< Initialize calibration (clear counters)
        void SMRequestPulses(void);     ///< Send N/S/E/W test pulses to mount
        void SMComputeCal(void);        ///< Measure pixel offset from test pulse

        // GUIDING PHASE
        void SMInitGuide(void);         ///< Load calibration, setup DEC compensation
        void SMComputeGuide(void);      ///< Calculate required pulses from measured drift

        // ABORT
        void SMAbort(void);             ///< Emergency stop all operations
};

extern "C" MODULE_INIT Guider *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
