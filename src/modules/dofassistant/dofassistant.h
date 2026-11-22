#ifndef DOFASSISTANT_MODULE_h_
#define DOFASSISTANT_MODULE_h_
#include <indimodule.h>
#include <fileio.h>
#include <functional>

#if defined(DOFASSISTANT_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

// Dark / offset(bias) / flat capture assistant.
//
// Two independent grids, started by their own action button, each with its
// own read-only "live" counterpart (same pattern as sequencer's "sequence"/
// "livesequence"): the profile-saved grid is pure user input, the live one
// is a snapshot taken when the run starts and is the only one touched while
// it runs (status light, shotprogress spinner) - editing the input grid
// mid-run never disturbs it.
//  - "sequence"/"livesequence" (startsequence/abortsequence): dark and
//    offset frames, one line per temperature/exposure/gain/offset/count
//    combination, built in bulk by the temperatures/gains/offsets/exposures
//    generator (reusing the deprecated darkassist's matrix-generation idea).
//  - "liveflatsequence" (startflats/abortflats): flat frames. There is no
//    profile-saved grid here - "flatfilters" (one dynamic on/off switch per
//    filter wheel slot, rebuilt from FILTER_NAME, "flat" device optional) and
//    "flatparams" (temperature/gain/offset/count/startexposure, asked once)
//    are combined at run start into one live line per switched-on filter
//    (or a single unfiltered line if no filter wheel is assigned). Exposure
//    is not a user input - each line is auto-calibrated at run time (see
//    flatCalibrationShoot()) to land the frame's mean ADU inside a target
//    band of the sensor's max ADU, then shot "count" times at the exposure
//    that converged (recorded on the live grid only).
//
// Both grids share the same camera device and the same underlying capture/
// save plumbing (requestCapture()/loadImageFromBlob()/saveAsFITSSimple()),
// only one of the two can run at a time (mRun).
class MODULE_INIT Dofassistant : public IndiModule
{
        Q_OBJECT

    public:
        Dofassistant(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Dofassistant();

        void onNewDevice      (INDI::BaseDevice dp) override     {} ;
        void onRemoveDevice   (INDI::BaseDevice dp) override     {} ;
        void onNewProperty    (INDI::Property property) override;
        void onRemoveProperty (INDI::Property property) override {} ;
        void onUpdateProperty (INDI::Property property) override {} ;

    protected:
        void onExternalEvent(OST::ExtEvent event) override;
        void refreshPreview() override;

    private:
        void updateProperty(INDI::Property property) override;
        void newBLOB(INDI::PropertyBlob pblob);

        enum class Run { None, DarkOffset, Flat };
        Run mRun = Run::None;

        QString mRunFolder;   // webroot/module/<timestamp>, set at run start
        QString mLineFolder;  // mRunFolder/<DARK|OFFSET|FLAT>/..., set per line
        int     mCurrentLine = -1;

        int     mShotsTotal = 0;
        int     mShotsRemaining = 0;

        // Whole-run progress ("progress.queue"), across every line of the
        // grid currently executing - independent of the per-line
        // "shotprogress" ("progress.line" mirrors it, same number, so both
        // spinners read the same thing while a line is in flight).
        int     mTotalShotsInRun = 0;
        int     mCompletedShotsInRun = 0;

        // Current line's own capture parameters, snapshotted at line start -
        // never re-read from the grid while the line is executing, same
        // reasoning as Sequencer's "livesequence" snapshot (issue #241):
        // editing the grid mid-run must never disturb the line in flight.
        QString mLineFrameType;   // "D" / "O" / "F"
        int     mLineGain = 0;
        int     mLineOffset = 0;
        double  mLineExposure = 0;  // dark/offset path only - flats use mCalExposure throughout
        int     mLineFilterIndex = 0;   // flats only - raw LOV key / FILTER_SLOT number, 0 = no wheel/no filter
        QString mLineFilterName;        // flats only - empty when mLineFilterIndex is 0

        // Cooling wait, shared by both grids.
        bool mWaitingCooling = false;
        std::function<void()> mCoolingReadyCallback;

        // Filter wheel wait, flats only - same shape as cooling above.
        bool mWaitingFilter = false;
        std::function<void()> mFilterReadyCallback;

        // Flat auto-exposure calibration, current line only.
        bool   mCalibrating = false;
        double mCalExposure = 0;
        int    mCalIteration = 0;
        double mCalTargetLow = 0;   // ADU, not %  - resolved once at line start
        double mCalTargetHigh = 0;

        void startDarkOffset();
        void startFlat();
        void abortRun(const QString &reason, bool isError);

        bool beginLine(const QString &frameType, double temperature, int gain, int offset,
                        const QString &subfolder);
        void requestCooling(double target, std::function<void()> onReady);
        void requestFilter(int slot, std::function<void()> onReady);
        void refreshFilterLov();
        void refreshFlatFilterSwitches();

        void buildLiveSequence();
        void buildLiveFlatSequence();

        void darkOffsetNextLine();
        void darkOffsetShoot();
        void darkOffsetFrameSaved();

        void flatNextLine();
        void flatCalibrationShoot();
        void flatCalibrationFrameMeasured(double meanAdu);
        void flatRealShoot();
        void flatFrameSaved();

        void generateDarkOffset();

        double maxAduForBitdepth();
        double frameMeanAdu(const OST::ImgData &dta) const;
};

extern "C" MODULE_INIT Dofassistant *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);
#endif
