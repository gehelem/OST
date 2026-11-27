#include "dofassistant.h"
#include "version.cc"

#include <QDir>
#include <QStorageInfo>
#include <QDateTime>
#include <cstring>
#include <utility>

Dofassistant *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    return new Dofassistant(name, label, profile, availableModuleLibs);
}

Dofassistant::Dofassistant(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)
{
    Q_INIT_RESOURCE(dofassistant);
    loadOstPropertiesFromFile(":dofassistant.json");

    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("description", "Dark / offset / flat capture assistant");
    setMetadata("template", "dofassistant");

    giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
    giveMeADevice("filter", "Filter wheel", INDI::BaseDevice::FILTER_INTERFACE);
    getEltString("devices", "filter")->setLovConstrained(true);
    getEltString("devices", "filter")->setNullable(true);
    defineMeAsSequencer();
    // Neither relevant to calibration frames: no optic/focal length math
    // (no plate solving here), and "parms" duplicates what each grid row
    // already carries itself (exposure/gain/offset) - deleted like the
    // deprecated darkassist did, rather than left around unused.
    deleteOstProperty("optic");
    deleteOstProperty("parms");

    // FILTER_SLOT is numeric - "filter" is declared "int" in
    // dofassistant.json, its LOV key is the real slot number. Flats only:
    // a dark/offset is taken with the camera shuttered/disconnected from
    // light, the filter in the path makes no difference. Just for display
    // on the read-only "liveflatsequence" grid - the user-facing selection
    // is "flatfilters" below, not this LOV.
    getEltInt("liveflatsequence", "filter")->setLovConstrained(true);
    getEltInt("liveflatsequence", "filter")->setNullable(true);

    // defineMeAsSequencer() already builds "actions" with startsequence/
    // abortsequence under an AtMostOne rule (one busy action at a time) -
    // these two more join the same property/rule for the flat grid.
    OST::PropertyMulti *pm = getProperty("actions");
    OST::ElementBool *b = new OST::ElementBool("startflats", "Start flats", "seq10", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("play_arrow");
    pm->addElt(b);
    b = new OST::ElementBool("abortflats", "Abort flats", "seq98", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("stop");
    pm->addElt(b);

    // One on/off switch per filter wheel slot, rebuilt whenever the wheel's
    // FILTER_NAME changes (refreshFlatFilterSwitches()) - replaces a
    // per-filter grid row, see the class comment above.
    OST::PropertyMulti *flatfilters = new OST::PropertyMulti("flatfilters", "Filters", OST::ReadWrite, "Flats", "",
            "18", true, false);
    createProperty(flatfilters);

    refreshFilterLov();
    refreshFlatFilterSwitches();
}

Dofassistant::~Dofassistant() {}

// ======================================================================
//  External events (buttons, generator)
// ======================================================================
void Dofassistant::onExternalEvent(OST::ExtEvent event)
{
    if (event.ev != OST::ExtEvType::SV)
        return;

    if (event.prpkey == "actions")
    {
        if (event.eltkey == "startsequence" && getBool(event.prpkey, event.eltkey)
                && getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
        {
            startDarkOffset();
        }
        if (event.eltkey == "abortsequence" && getBool(event.prpkey, event.eltkey)
                && getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
        {
            abortRun("Aborted", false);
        }
        if (event.eltkey == "startflats" && getBool(event.prpkey, event.eltkey)
                && getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
        {
            startFlat();
        }
        if (event.eltkey == "abortflats" && getBool(event.prpkey, event.eltkey)
                && getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
        {
            abortRun("Aborted", false);
        }
        return;
    }

    if (event.prpkey == "generate")
    {
        if (event.eltkey == "create" && getBool(event.prpkey, event.eltkey))
        {
            getProperty("sequence")->clearGrid();
            generateDarkOffset();
            getEltBool("generate", "create")->setValue(false, true);
        }
        if (event.eltkey == "append" && getBool(event.prpkey, event.eltkey))
        {
            generateDarkOffset();
            getEltBool("generate", "append")->setValue(false, true);
        }
        if (event.eltkey == "reset" && getBool(event.prpkey, event.eltkey))
        {
            getProperty("sequence")->clearGrid();
            getEltBool("generate", "reset")->setValue(false, true);
        }
    }
}

// Cross product of the temperatures/exposures/gains/offsets grids, tagged
// with generate.frametype and generatecount.value, appended to "sequence".
// Reused unchanged from the deprecated darkassist (one row per combination -
// the fastest way to build a full dark/offset library across several
// temperatures and gain/offset settings).
void Dofassistant::generateDarkOffset()
{
    QString frametype = getString("generate", "frametype");
    int count = getInt("generatecount", "value");

    for (int t = 0; t < getProperty("temperatures")->getGrid().size(); t++)
    {
        getProperty("temperatures")->fetchLine(t);
        double temperature = getFloat("temperatures", "values");
        for (int e = 0; e < getProperty("exposures")->getGrid().size(); e++)
        {
            getProperty("exposures")->fetchLine(e);
            double exposure = getFloat("exposures", "values");
            for (int g = 0; g < getProperty("gains")->getGrid().size(); g++)
            {
                getProperty("gains")->fetchLine(g);
                int gain = getInt("gains", "values");
                for (int o = 0; o < getProperty("offsets")->getGrid().size(); o++)
                {
                    getProperty("offsets")->fetchLine(o);
                    int offset = getInt("offsets", "values");

                    getEltString("sequence", "frametype")->setValue(frametype);
                    getEltFloat("sequence", "temperature")->setValue(temperature);
                    getEltFloat("sequence", "exposure")->setValue(exposure);
                    getEltInt("sequence", "gain")->setValue(gain);
                    getEltInt("sequence", "offset")->setValue(offset);
                    getEltInt("sequence", "count")->setValue(count);
                    getProperty("sequence")->push();
                }
            }
        }
    }
}

// Snapshots the "sequence" config grid into "livesequence" - not saved to
// the profile, this is what's shown/updated while a run is in progress, so
// editing "sequence" mid-run never disturbs it. Each line starts its status
// at idle and its progress column at 0. Same pattern as sequencer's
// buildLiveSequence().
void Dofassistant::buildLiveSequence()
{
    getProperty("livesequence")->clearGrid();
    mTotalShotsInRun = 0;

    for (int i = 0; i < getProperty("sequence")->getGrid().count(); i++)
    {
        getProperty("sequence")->fetchLine(i);
        QString frametype  = getString("sequence", "frametype");
        double temperature = getFloat("sequence", "temperature");
        double exposure     = getFloat("sequence", "exposure");
        int gain             = getInt("sequence", "gain");
        int offset           = getInt("sequence", "offset");
        int count             = getInt("sequence", "count");
        mTotalShotsInRun += count;

        QVariantMap values;
        values["frametype"]   = frametype;
        values["temperature"] = temperature;
        values["exposure"]    = exposure;
        values["gain"]        = gain;
        values["offset"]      = offset;
        values["count"]       = count;
        getProperty("livesequence")->newLine(values);

        getEltLight("livesequence", "status")->setValue(OST::State::Idle, false);
        getEltPrg("livesequence", "shotprogress")->setPrgValue(0.0, false);
        getEltPrg("livesequence", "shotprogress")->setDynLabel("Queued", false);
        getProperty("livesequence")->updateLine(getProperty("livesequence")->getGrid().count() - 1);
    }
}

// Builds "liveflatsequence" from "flatfilters" (which slots are switched on)
// and "flatparams" (the one shared temperature/gain/offset/count/
// startexposure) - one line per switched-on filter, or a single unfiltered
// line (filter 0, see requestFilter()'s slot<=0 guard) if "flatfilters" has
// no switches at all, i.e. no filter wheel is assigned. "lastexposure"/
// "lastmeanadu" are run results, not input - always start at 0.
void Dofassistant::buildLiveFlatSequence()
{
    getProperty("liveflatsequence")->clearGrid();
    mTotalShotsInRun = 0;

    double temperature   = getFloat("flatparams", "temperature");
    int gain               = getInt("flatparams", "gain");
    int offset             = getInt("flatparams", "offset");
    int count               = getInt("flatparams", "count");
    double startexposure   = getFloat("flatparams", "startexposure");

    // "slots" is a Qt macro (signals/slots), picking that name here would
    // silently swallow the declaration - selectedSlots instead.
    OST::PropertyMulti *ff = getProperty("flatfilters");
    QList<int> selectedSlots;
    for (const QString &key : ff->getElts()->keys())
        if (getBool("flatfilters", key))
            selectedSlots << key.mid(4).toInt();
    std::sort(selectedSlots.begin(), selectedSlots.end());
    if (ff->getElts()->count() == 0)
        selectedSlots << 0;

    for (int filter : selectedSlots)
    {
        mTotalShotsInRun += count;

        QVariantMap values;
        values["filter"]        = filter;
        values["temperature"]   = temperature;
        values["gain"]          = gain;
        values["offset"]        = offset;
        values["count"]         = count;
        values["startexposure"] = startexposure;
        values["lastexposure"]  = 0.0;
        values["lastmeanadu"]   = 0.0;
        getProperty("liveflatsequence")->newLine(values);

        getEltLight("liveflatsequence", "status")->setValue(OST::State::Idle, false);
        getEltPrg("liveflatsequence", "shotprogress")->setPrgValue(0.0, false);
        getEltPrg("liveflatsequence", "shotprogress")->setDynLabel("Queued", false);
        getProperty("liveflatsequence")->updateLine(getProperty("liveflatsequence")->getGrid().count() - 1);
    }
}

// ======================================================================
//  Run control - dark / offset
// ======================================================================
void Dofassistant::startDarkOffset()
{
    if (mRun != Run::None)
    {
        logWarning("dofassistant: a run is already active, ignoring startsequence", {});
        getEltBool("actions", "startsequence")->setValue(false, true);
        return;
    }
    if (getProperty("sequence")->getGrid().size() == 0)
    {
        setStateEvent(OST::Error, "error", "emptysequence", "Sequence is empty");
        getEltBool("actions", "startsequence")->setValue(false, true);
        return;
    }

    mRun = Run::DarkOffset;
    mRunFolder = getWebroot() + "/" + getModuleName() + "/"
                 + QDateTime::currentDateTime().toString("yyyyMMdd-hh-mm-ss");
    QDir dir;
    dir.mkpath(mRunFolder);

    if (!isServerConnected())
        connectIndi();
    if (!connectDevice(getString("devices", "camera")))
    {
        setStateEvent(OST::Error, "error", "deviceerror", "Camera not connected");
        mRun = Run::None;
        getEltBool("actions", "startsequence")->setValue(false, true);
        return;
    }
    setBLOBMode(B_ALSO, getString("devices", "camera").toStdString().c_str(), nullptr);
    frameReset(getString("devices", "camera"));

    getProperty("actions")->setState(OST::Busy, true);
    setStateEvent(OST::Busy, "running", "startsequence", "Starting dark/offset sequence");

    mCompletedShotsInRun = 0;
    buildLiveSequence();
    getEltPrg("progress", "queue")->setPrgValue(0.0, false);
    getEltPrg("progress", "queue")->setDynLabel("Running", true);

    mCurrentLine = -1;
    darkOffsetNextLine();
}

void Dofassistant::darkOffsetNextLine()
{
    int previous = mCurrentLine;
    mCurrentLine++;

    if (previous >= 0 && previous < getProperty("livesequence")->getGrid().count())
    {
        getProperty("livesequence")->fetchLine(previous);
        getEltLight("livesequence", "status")->setValue(OST::State::Ok, false);
        getProperty("livesequence")->updateLine(previous);
    }

    if (mCurrentLine >= getProperty("livesequence")->getGrid().count())
    {
        setStateEvent(OST::Ok, "ready", "sequencedone", "Dark/offset sequence finished");
        getProperty("actions")->setState(OST::Ok, true);
        getEltBool("actions", "startsequence")->setValue(false, true);
        getEltPrg("progress", "queue")->setPrgValue(100.0, false);
        getEltPrg("progress", "queue")->setDynLabel("Finished", true);
        mRun = Run::None;
        return;
    }

    getProperty("livesequence")->fetchLine(mCurrentLine);
    QString frametype   = getString("livesequence", "frametype");
    double temperature  = getFloat("livesequence", "temperature");
    double exposure      = getFloat("livesequence", "exposure");
    int gain              = getInt("livesequence", "gain");
    int offset            = getInt("livesequence", "offset");
    mShotsTotal           = getInt("livesequence", "count");
    mShotsRemaining       = mShotsTotal;
    mLineExposure         = exposure;

    getEltLight("livesequence", "status")->setValue(OST::State::Busy, false);
    getProperty("livesequence")->updateLine(mCurrentLine);

    QString sub = QString("TEMP_%1_EXP_%2_GAIN_%3_OFFSET_%4")
                  .arg(temperature).arg(exposure).arg(gain).arg(offset);
    sub.replace(".", "_").replace(",", "_").replace("-", "minus");

    beginLine(frametype, temperature, gain, offset, sub);
    requestCooling(temperature, [this]() { darkOffsetShoot(); });
}

void Dofassistant::darkOffsetShoot()
{
    requestCapture(getString("devices", "camera"), mLineExposure, mLineGain, mLineOffset);
    double linePercent = 100.0 * (mShotsTotal - mShotsRemaining) / mShotsTotal;
    getEltPrg("livesequence", "shotprogress")->setPrgValue(linePercent, false);
    getEltPrg("livesequence", "shotprogress")->setDynLabel(
        QString::number(mShotsTotal - mShotsRemaining + 1) + "/" + QString::number(mShotsTotal), true);
    getProperty("livesequence")->updateLine(mCurrentLine);
    getEltPrg("progress", "line")->setPrgValue(linePercent, true);
}

void Dofassistant::darkOffsetFrameSaved()
{
    mShotsRemaining--;
    mCompletedShotsInRun++;
    getProperty("livesequence")->updateLine(mCurrentLine);
    if (mTotalShotsInRun > 0)
        getEltPrg("progress", "queue")->setPrgValue(100.0 * mCompletedShotsInRun / mTotalShotsInRun, true);
    if (mShotsRemaining > 0)
        darkOffsetShoot();
    else
        darkOffsetNextLine();
}

// ======================================================================
//  Run control - flats
// ======================================================================
void Dofassistant::startFlat()
{
    if (mRun != Run::None)
    {
        logWarning("dofassistant: a run is already active, ignoring startflats", {});
        getEltBool("actions", "startflats")->setValue(false, true);
        return;
    }

    // Safe to build before mRun is set - buildLiveFlatSequence() only
    // touches "liveflatsequence". An empty result means a filter wheel is
    // assigned but no slot is switched on in "flatfilters".
    buildLiveFlatSequence();
    if (getProperty("liveflatsequence")->getGrid().size() == 0)
    {
        setStateEvent(OST::Error, "error", "emptysequence", "No filter selected");
        getEltBool("actions", "startflats")->setValue(false, true);
        return;
    }

    mRun = Run::Flat;
    mRunFolder = getWebroot() + "/" + getModuleName() + "/"
                 + QDateTime::currentDateTime().toString("yyyyMMdd-hh-mm-ss");
    QDir dir;
    dir.mkpath(mRunFolder);

    if (!isServerConnected())
        connectIndi();
    if (!connectDevice(getString("devices", "camera")))
    {
        setStateEvent(OST::Error, "error", "deviceerror", "Camera not connected");
        mRun = Run::None;
        getEltBool("actions", "startflats")->setValue(false, true);
        return;
    }
    setBLOBMode(B_ALSO, getString("devices", "camera").toStdString().c_str(), nullptr);
    frameReset(getString("devices", "camera"));

    getProperty("actions")->setState(OST::Busy, true);
    setStateEvent(OST::Busy, "running", "startflats", "Starting flat sequence");

    mCompletedShotsInRun = 0;
    getEltPrg("progress", "queue")->setPrgValue(0.0, false);
    getEltPrg("progress", "queue")->setDynLabel("Running", true);

    mCurrentLine = -1;
    flatNextLine();
}

void Dofassistant::flatNextLine()
{
    int previous = mCurrentLine;
    mCurrentLine++;

    if (previous >= 0 && previous < getProperty("liveflatsequence")->getGrid().count())
    {
        getProperty("liveflatsequence")->fetchLine(previous);
        getEltLight("liveflatsequence", "status")->setValue(OST::State::Ok, false);
        getProperty("liveflatsequence")->updateLine(previous);
    }

    if (mCurrentLine >= getProperty("liveflatsequence")->getGrid().count())
    {
        setStateEvent(OST::Ok, "ready", "sequencedone", "Flat sequence finished");
        getProperty("actions")->setState(OST::Ok, true);
        getEltBool("actions", "startflats")->setValue(false, true);
        getEltPrg("progress", "queue")->setPrgValue(100.0, false);
        getEltPrg("progress", "queue")->setDynLabel("Finished", true);
        mRun = Run::None;
        return;
    }

    getProperty("liveflatsequence")->fetchLine(mCurrentLine);
    double temperature = getFloat("liveflatsequence", "temperature");
    int gain             = getInt("liveflatsequence", "gain");
    int offset           = getInt("liveflatsequence", "offset");
    int filterIndex       = getInt("liveflatsequence", "filter");
    mShotsTotal          = getInt("liveflatsequence", "count");
    mShotsRemaining      = mShotsTotal;
    mCalExposure         = qMax(0.00001, getFloat("liveflatsequence", "startexposure"));
    mCalIteration        = 0;
    mCalibrating         = true;

    const auto &filterLov = getEltInt("liveflatsequence", "filter")->getLov();
    mLineFilterIndex = filterIndex;
    mLineFilterName  = filterLov.contains(filterIndex) ? filterLov[filterIndex] : QString();

    double maxAdu = maxAduForBitdepth();
    mCalTargetLow  = maxAdu * getFloat("calibration", "targetlow")  / 100.0;
    mCalTargetHigh = maxAdu * getFloat("calibration", "targethigh") / 100.0;

    getEltLight("liveflatsequence", "status")->setValue(OST::State::Busy, false);
    getProperty("liveflatsequence")->updateLine(mCurrentLine);

    QString sub = QString("TEMP_%1_GAIN_%2_OFFSET_%3").arg(temperature).arg(gain).arg(offset);
    sub.replace(".", "_").replace(",", "_").replace("-", "minus");
    if (!mLineFilterName.isEmpty())
        sub = mLineFilterName + "_" + sub;

    beginLine("F", temperature, gain, offset, sub);
    requestFilter(filterIndex, [this, temperature]()
    {
        requestCooling(temperature, [this]() { flatCalibrationShoot(); });
    });
}

void Dofassistant::flatCalibrationShoot()
{
    requestCapture(getString("devices", "camera"), mCalExposure, mLineGain, mLineOffset);
    getEltPrg("liveflatsequence", "shotprogress")->setDynLabel(
        "Calibrating " + QString::number(mCalIteration + 1) + "/"
        + QString::number(getInt("calibration", "maxiterations")), true);
}

// Proportional scaling toward the target band's midpoint: flats are close
// enough to linear in exposure time (well away from saturation, which is
// exactly what the target band stays under) that a simple rule-of-three on
// the measured mean ADU converges in a couple of shots in practice.
void Dofassistant::flatCalibrationFrameMeasured(double meanAdu)
{
    mCalIteration++;

    getEltFloat("liveflatsequence", "lastmeanadu")->setValue(meanAdu, false);
    getProperty("liveflatsequence")->updateLine(mCurrentLine);

    bool inBand = meanAdu >= mCalTargetLow && meanAdu <= mCalTargetHigh;
    bool giveUp = mCalIteration >= getInt("calibration", "maxiterations");

    if (inBand || giveUp)
    {
        if (!inBand)
            logWarning("dofassistant: flat calibration did not converge after %1 shots (mean ADU %2) - "
                       "using it anyway", {QString::number(mCalIteration), QString::number(meanAdu, 'f', 0)});

        getEltFloat("liveflatsequence", "lastexposure")->setValue(mCalExposure, false);
        getProperty("liveflatsequence")->updateLine(mCurrentLine);

        mCalibrating = false;
        flatRealShoot();
        return;
    }

    double target = (mCalTargetLow + mCalTargetHigh) / 2.0;
    if (meanAdu > 1.0)
        mCalExposure = qBound(0.00001, mCalExposure * (target / meanAdu), 900.0);
    else
        // Frame is essentially black - a plain rule-of-three would barely
        // move the exposure (target/meanAdu would be enormous but gets
        // clamped anyway); jump harder to not waste iterations on it.
        mCalExposure = qBound(0.00001, mCalExposure * 4.0, 900.0);

    flatCalibrationShoot();
}

void Dofassistant::flatRealShoot()
{
    requestCapture(getString("devices", "camera"), mCalExposure, mLineGain, mLineOffset);
    double linePercent = 100.0 * (mShotsTotal - mShotsRemaining) / mShotsTotal;
    getEltPrg("liveflatsequence", "shotprogress")->setPrgValue(linePercent, false);
    getEltPrg("liveflatsequence", "shotprogress")->setDynLabel(
        QString::number(mShotsTotal - mShotsRemaining + 1) + "/" + QString::number(mShotsTotal), true);
    getProperty("liveflatsequence")->updateLine(mCurrentLine);
    getEltPrg("progress", "line")->setPrgValue(linePercent, true);
}

void Dofassistant::flatFrameSaved()
{
    mShotsRemaining--;
    mCompletedShotsInRun++;
    getProperty("liveflatsequence")->updateLine(mCurrentLine);
    if (mTotalShotsInRun > 0)
        getEltPrg("progress", "queue")->setPrgValue(100.0 * mCompletedShotsInRun / mTotalShotsInRun, true);
    if (mShotsRemaining > 0)
        flatRealShoot();
    else
        flatNextLine();
}

// ======================================================================
//  Shared: line setup, cooling, abort
// ======================================================================
bool Dofassistant::beginLine(const QString &frameType, double /*temperature*/, int gain, int offset,
                              const QString &subfolder)
{
    mLineFrameType = frameType;
    mLineGain = gain;
    mLineOffset = offset;

    QString camera = getString("devices", "camera");
    QString typeFolder = (frameType == "D") ? "DARK" : (frameType == "O") ? "OFFSET" : "FLAT";
    sendModNewSwitch(camera, "CCD_FRAME_TYPE",
                      frameType == "D" ? "FRAME_DARK" : frameType == "O" ? "FRAME_BIAS" : "FRAME_FLAT",
                      ISS_ON);

    mLineFolder = mRunFolder + "/" + typeFolder + "/" + subfolder;
    QDir dir;
    dir.mkpath(mLineFolder);
    return true;
}

void Dofassistant::requestCooling(double target, std::function<void()> onReady)
{
    QString camera = getString("devices", "camera");
    if (!getBool("calibration", "enablecooling") || !getDevice(camera.toStdString().c_str()).isValid())
    {
        onReady();
        return;
    }
    mWaitingCooling = true;
    mCoolingReadyCallback = onReady;
    setStateEvent(OST::Busy, "cooling", "waitcooling", "Waiting for camera temperature");
    sendModNewNumber(camera, "CCD_TEMPERATURE", "CCD_TEMPERATURE_VALUE", target);
}

void Dofassistant::requestFilter(int slot, std::function<void()> onReady)
{
    QString filterDevice = getString("devices", "filter");
    // No wheel configured, or "no filter" selected for this line (slot <= 0,
    // FILTER_SLOT is 1-based): nothing to wait for.
    if (filterDevice.isEmpty() || !getDevice(filterDevice.toStdString().c_str()).isValid() || slot <= 0)
    {
        onReady();
        return;
    }
    if (!getEltInt("liveflatsequence", "filter")->getLov().contains(slot))
    {
        // Stale slot (wheel now reports fewer filters than when the grid
        // line was created) - skip the filter change rather than send a
        // slot number the driver would reject, same reasoning as
        // Sequencer's own FILTER_SLOT guard.
        logWarning("dofassistant: filter slot %1 is not valid on this wheel - skipping filter change",
        {QString::number(slot)});
        onReady();
        return;
    }
    mWaitingFilter = true;
    mFilterReadyCallback = onReady;
    setStateEvent(OST::Busy, "filter", "waitfilter", "Waiting for filter wheel");
    sendModNewNumber(filterDevice, "FILTER_SLOT", "FILTER_SLOT_VALUE", slot);
}

void Dofassistant::refreshFilterLov()
{
    // Issue #294 - called from this module's own INDI thread (onNewProperty()/
    // updateProperty()); the whole body is deferred unconditionally, same
    // reasoning as navigator.cpp/sequencer.cpp's own refreshFilterLov().
    // lovClear()/lovAdd() mutate the element directly, with no
    // synchronization against the main thread's own concurrent JSON
    // serialization of that same element.
    invokeOnMainThread([this]()
    {
        // Always clear first: a filter device that was unassigned or went
        // invalid must not leave stale filter names in the LOV - display only,
        // on the read-only "liveflatsequence" grid.
        getEltInt("liveflatsequence", "filter")->lovClear();

        INDI::BaseDevice dp = getDevice(getString("devices", "filter").toStdString().c_str());
        if (!dp.isValid())
            return;

        INDI::PropertyText txt = dp.getText("FILTER_NAME");
        if (!txt.isValid())
            return;

        // FILTER_SLOT is 1-based: slot i+1 is named by FILTER_NAME's i-th text.
        for (int i = 0; i < txt.count(); i++)
            getEltInt("liveflatsequence", "filter")->lovAdd((int)(i + 1), txt[i].getText());
    });
}

// Rebuilds "flatfilters" (one on/off switch per filter wheel slot) from
// FILTER_NAME. Element labels are fixed at construction (no setter), so a
// renamed/resized wheel means deleting and recreating every switch - the
// slot-keyed on/off state is snapshotted first and carried over, so a
// filter that is still present at the same slot keeps its selection.
void Dofassistant::refreshFlatFilterSwitches()
{
    // Issue #294 - called from this module's own INDI thread (onNewProperty()/
    // updateProperty()); the whole body is deferred unconditionally. Beyond
    // the plain model-write race, this one also calls `new OST::ElementBool`
    // - PropertyMulti/ElementBase take their Qt thread affinity from
    // whichever thread calls `new` on them, and need that to be the main
    // thread, not this INDI client's own socket thread (no Qt event loop
    // there - see invokeOnMainThread()'s own comment in indimodule.h).
    invokeOnMainThread([this]()
    {
        OST::PropertyMulti *pm = getProperty("flatfilters");

        QMap<int, bool> previousSelection;
        for (const QString &key : pm->getElts()->keys())
            previousSelection[key.mid(4).toInt()] = getBool("flatfilters", key);
        for (const QString &key : pm->getElts()->keys())
            pm->deleteElt(key);

        INDI::BaseDevice dp = getDevice(getString("devices", "filter").toStdString().c_str());
        if (!dp.isValid())
            return;

        INDI::PropertyText txt = dp.getText("FILTER_NAME");
        if (!txt.isValid())
            return;

        // FILTER_SLOT is 1-based: slot i+1 is named by FILTER_NAME's i-th text.
        for (int i = 0; i < txt.count(); i++)
        {
            int slot = i + 1;
            QString key = "slot" + QString::number(slot);
            OST::ElementBool *b = new OST::ElementBool(key, txt[i].getText(), QString::number(slot), "");
            b->setAutoUpdate(true);
            b->setDirectEdit(true);
            b->setValue(previousSelection.value(slot, false), false);
            pm->addElt(b);
        }
    });
}

void Dofassistant::abortRun(const QString &reason, bool isError)
{
    if (mRun == Run::None)
        return;

    sendModNewSwitch(getString("devices", "camera"), "CCD_ABORT_EXPOSURE", "ABORT", ISS_ON);

    QString grid = (mRun == Run::DarkOffset) ? "livesequence" : "liveflatsequence";
    if (mCurrentLine >= 0 && mCurrentLine < getProperty(grid)->getGrid().count())
    {
        getProperty(grid)->fetchLine(mCurrentLine);
        getEltLight(grid, "status")->setValue(isError ? OST::State::Error : OST::State::Idle, false);
        getProperty(grid)->updateLine(mCurrentLine);
    }

    getEltPrg("progress", "queue")->setDynLabel(reason, true);

    getProperty("actions")->setState(isError ? OST::Error : OST::Ok, true);
    getEltBool("actions", "startsequence")->setValue(false, true);
    getEltBool("actions", "abortsequence")->setValue(false, true);
    getEltBool("actions", "startflats")->setValue(false, true);
    getEltBool("actions", "abortflats")->setValue(false, true);
    setStateEvent(isError ? OST::Error : OST::Ok, "idle", "abort", reason);

    mRun = Run::None;
    mCalibrating = false;
    mWaitingCooling = false;
    mCoolingReadyCallback = nullptr;
    mWaitingFilter = false;
    mFilterReadyCallback = nullptr;
    mCurrentLine = -1;
}

double Dofassistant::maxAduForBitdepth()
{
    return (getInt("calibration", "bitdepth") == 8) ? 255.0 : 65535.0;
}

double Dofassistant::frameMeanAdu(const OST::ImgData &dta) const
{
    if (dta.channels <= 0)
        return 0.0;
    double sum = 0;
    for (int c = 0; c < dta.channels; c++)
        sum += dta.mean[c];
    return sum / dta.channels;
}

void Dofassistant::onNewProperty(INDI::Property property)
{
    if (property.getDeviceName() == getString("devices", "filter") &&
            QString(property.getName()) == "FILTER_NAME")
    {
        refreshFilterLov();
        refreshFlatFilterSwitches();
    }
}

// ======================================================================
//  INDI property updates / BLOB reception
// ======================================================================
void Dofassistant::updateProperty(INDI::Property property)
{
    // Chain up: IndiModule::updateProperty() refreshes devices.*'s own LOV
    // on a CONNECTION change, and runs the shared captureprogress/timeout
    // watchdog (issue #276) - skipping this silently loses both.
    IndiModule::updateProperty(property);

    // FILTER_NAME isn't always freshly defined (onNewProperty() below) by
    // the time a filter wheel connects - some drivers update the same
    // property in place once their saved config loads. Not gated by mRun:
    // the grid's filter LOV must stay current even outside a run.
    if (property.getDeviceName() == getString("devices", "filter") &&
            QString(property.getName()) == "FILTER_NAME")
    {
        refreshFilterLov();
        refreshFlatFilterSwitches();
        return;
    }

    if (property.getDeviceName() == getString("devices", "filter") &&
            QString(property.getName()) == "FILTER_SLOT" && property.getState() == IPS_OK)
    {
        // Issue #294 - mWaitingFilter is also written from abortRun()
        // (main thread); check-and-clear it and the callback it gates are
        // moved together onto the main thread instead of touching it
        // directly from here.
        invokeOnMainThread([this]()
        {
            if (!mWaitingFilter)
                return;
            mWaitingFilter = false;
            std::function<void()> cb = mFilterReadyCallback;
            mFilterReadyCallback = nullptr;
            if (cb)
                cb();
        });
        return;
    }

    if (QString(property.getDeviceName()) != getString("devices", "camera"))
        return;

    if (strcmp(property.getName(), "CCD1") == 0)
    {
        newBLOB(property);
        return;
    }

    if (property.getState() == IPS_ALERT)
    {
        logWarning("dofassistant: camera reported an error, aborting", {});
        // Issue #294 - mRun is also written from onExternalEvent()/
        // startDarkOffset()/startFlat()/flatCalibrationFrameMeasured()
        // (main thread); check it and react as one step there instead of
        // reading it directly from this (INDI) thread.
        invokeOnMainThread([this]()
        {
            if (mRun != Run::None)
                abortRun("Camera error", true);
        });
        return;
    }

    if (QString(property.getName()) == "CCD_TEMPERATURE" && property.getState() == IPS_OK)
    {
        // Issue #294 - mWaitingCooling/mRun are also written from the main
        // thread; check-and-clear them and the callback they gate are
        // moved together onto the main thread instead of touching them
        // directly from here.
        invokeOnMainThread([this]()
        {
            if (mRun == Run::None || !mWaitingCooling)
                return;
            mWaitingCooling = false;
            std::function<void()> cb = mCoolingReadyCallback;
            mCoolingReadyCallback = nullptr;
            if (cb)
                cb();
        });
    }
}

void Dofassistant::newBLOB(INDI::PropertyBlob pblob)
{
    if (QString(pblob.getDeviceName()) != getString("devices", "camera"))
        return;

    // Issue #294 - mRun/mCalibrating are also written from the main
    // thread (onExternalEvent()/startDarkOffset()/startFlat()/
    // flatCalibrationFrameMeasured()/abortRun()); read them as one step
    // there instead of touching them directly from this (INDI) thread,
    // same reasoning as focus.cpp/sequencer.cpp/navigator.cpp/guider.cpp's
    // own newBLOB() guards. The heavy decode below still runs on this
    // thread.
    std::pair<Run, bool> runState = invokeOnMainThreadBlocking<std::pair<Run, bool>>([this]()
    {
        return std::make_pair(mRun, mCalibrating);
    });
    Run run = runState.first;
    bool calibrating = runState.second;

    if (run == Run::None)
        return;

    // Calibration test shots (flats only): measured, never saved/counted.
    if (run == Run::Flat && calibrating)
    {
        double meanAdu = 0.0;
        loadImageFromBlob(pblob, 64, [this, &meanAdu]()
        {
            refreshPreview();
            meanAdu = frameMeanAdu(currentImage()->ImgStats());
        });
        // newBLOB runs on the INDI client thread - the next calibration
        // decision (possibly another capture request) is queued onto the
        // module's own thread, same reasoning as Navigator's onUpdateProperty.
        invokeOnMainThread([this, meanAdu]() { flatCalibrationFrameMeasured(meanAdu); });
        return;
    }

    // Real shot (dark, offset, or a flat past calibration): saved and counted.
    loadImageFromBlob(pblob, 64, [this]()
    {
        refreshPreview();

        QStorageInfo storage(mLineFolder);
        qint64 freeBytes  = storage.bytesFree();
        qint64 totalBytes = storage.bytesTotal();
        if (totalBytes > 0 && freeBytes * 100 / totalBytes < getMinFreePercent())
        {
            logWarning("dofassistant: disk too full (%1 MB free) - frame not saved: %2",
            {QString::number(freeBytes / (1024 * 1024)), mLineFolder});
        }
        else
        {
            QString tt = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss_zzz");
            QString name = (mLineFrameType == "D") ? "DARK" : (mLineFrameType == "O") ? "OFFSET" : "FLAT";
            currentImage()->saveAsFITSSimple(mLineFolder + "/" + name + "_" + tt + ".FITS");
        }
    });

    invokeOnMainThread([this, run]()
    {
        if (run == Run::DarkOffset)
            darkOffsetFrameSaved();
        else if (run == Run::Flat)
            flatFrameSaved();
    });
}

void Dofassistant::refreshPreview()
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    QImage rawImage = img->getRawQImage();
    QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
    im.setColorTable(rawImage.colorTable());
    int quality = getInt("imgparms", "jpegquality");
    atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);

    OST::ImgData dta = img->ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    // Issue #294 - called from both the main thread (onStretchModeChanged())
    // and this module's own INDI thread (newBLOB()'s loadImageFromBlob
    // afterLoad) - only the final model write needs deferring onto the
    // main thread, the decode/jpeg save above stays where it runs.
    invokeOnMainThread([this, dta]()
    {
        getEltImg("image", "image")->setValue(dta, true);
    });
}
