/**
 * @file guider.cpp
 * @brief Autoguiding module for OST - Corrects telescope tracking drift
 *
 * This module implements a complete autoguiding system with three phases:
 *   1. INITIALIZATION: Connect devices, capture reference star field
 *   2. CALIBRATION: Measure how many pixels correspond to 1ms pulse in each direction
 *   3. GUIDING: Continuous loop - detect drift, send correcting pulses
 *
 * Algorithm: the star field drift between frames is measured by voting for the
 * dominant translation between the two star lists, then a robust refit (see
 * startracker.{h,cpp}).
 *
 * Workflow:
 *   User clicks "Calibrate & Guide" → SMInit → SMCalibration → SMGuide (loops)
 *
 * Key compensation:
 *   - DEC compensation: RA pulses scaled by cos(mount_DEC) (critical at high latitudes!)
 *   - Pier-side: Optionally reverses RA/DEC corrections when mount flips (configurable)
 *
 * @note RMS buffers (mDRAvector, mDDEvector) are bounded by rmsOver parameter from guidemisc
 * @todo Implement full PID controller (currently P only - good enough for most mounts)
 * @todo Add timeout/retry mechanism for INDI command failures
 */

#include "guider.h"
#include "version.cc"
#include <solverprofiles.h>
#include <QRandomGenerator>
#include <QPainter>

/// Convert a solver star list to the star-tracker's lightweight representation.
static QVector<startracker::Star> toTrackStars(const QList<FITSImage::Star> &in)
{
    QVector<startracker::Star> out;
    out.reserve(in.size());
    for (const FITSImage::Star &s : in)
        out.push_back({s.x, s.y, s.flux});
    return out;
}

#define PI 3.14159265

/// Flat {key: value} dump of a property's current element values, reusing
/// the same JSON dumper the websocket layer uses for "set all" events - for
/// the OST session log's param dumps (session_start / param_change).
static QJsonObject dumpPropertyValues(OST::PropertyMulti *prop)
{
    OST::PropertyJsonDumper d(OST::EvType::ea, QVariant(), nullptr, nullptr);
    prop->accept(&d);
    return d.getResult()["e"].toObject();
}

/**
 * @brief Plugin entry point - called by OST to load module
 * @return New Guider instance
 */
Guider *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Guider *basemodule = new Guider(name, label, profile, availableModuleLibs);
    return basemodule;
}

/**
 * @brief Constructor - Initialize guider module
 *
 * Sets up:
 *   - Properties from guider.json (parameters, results, grids)
 *   - Three state machines (Init, Calibration, Guide)
 *   - INDI device requirements (camera, guider mount interface)
 *   - Module role declaration (defineMeAsGuider)
 *   - Custom "Reset calibration" button
 */
Guider::Guider(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)
{
    // Load property definitions from guider.json
    loadOstPropertiesFromFile(":guider.json");

    // Set module metadata
    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Guider module");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("template", "guider");

    // Build the three state machines that orchestrate the guiding workflow
    buildInitStateMachines();
    buildCalStateMachines();
    buildGuideStateMachines();

    // A standalone "calibrate" session (not chained into guiding) reaches its
    // own final state without ever going through SMAbort - close the session
    // log here in that case. mSessionLogCalibrateOnly is set by the action
    // handlers below before the state machines are started, so this is
    // reliable regardless of signal/slot firing order.
    connect(&mSMCalibration, &QStateMachine::finished, this, [this]()
    {
        if (mSessionLogCalibrateOnly)
            closeSessionLog();
    });

    // Declare required INDI devices
    // Role names match the equipment rig vocabulary (EQUIPMENT_ROLES,
    // equipmentmodel.js) rather than the generic "camera"/"mount" used by
    // every other module: this module's own camera IS the guide camera,
    // and its mount link is the ST4/guide-pulse target, not a telescope
    // mount to slew - reusing "camera"/"mount" here would collide with a
    // rig's main-imaging-camera row once a rig's devices are assigned to
    // a module automatically (issue #262 follow-up).
    giveMeADevice("guidecamera", "Camera", INDI::BaseDevice::CCD_INTERFACE);        // Guiding camera
    giveMeADevice("guidest4", "Guide via", INDI::BaseDevice::GUIDER_INTERFACE);     // Mount guide interface

    // Register this module as the guider - defineMeAsGuider() now creates
    // all 5 shared "guiding family" actions (abortguider/guide/calibrate/
    // dither/resetcalibration), previously only 3; the extra 2 used to be
    // added by hand right here and in blindpec.cpp, independently.
    defineMeAsGuider();

    // Watchdog: the state machines wait on INDI callbacks (exposure BLOB, pulse
    // completion, frame reset, SEP). If one never arrives the machine would hang
    // forever - fire an Abort instead. It is single-shot and re-armed at every
    // hardware step (start() restarts it), so it is never stopped from the INDI
    // / solver callback threads - only from SMAbort (module thread). A stray
    // fire after a sequence finished cleanly just no-ops.
    mWatchdog.setSingleShot(true);
    connect(&mWatchdog, &QTimer::timeout, this, [this]()
    {
        if (!mSMInit.isRunning() && !mSMCalibration.isRunning() && !mSMGuide.isRunning())
            return;
        logError("Watchdog: no hardware response for %1 s - aborting", {QString::number(mWatchdog.interval() / 1000)});
        setStateEvent(OST::Error, "error", "timeout", "hardware timeout");
        emit Abort();
    });
}

void Guider::armWatchdog()
{
    int t = getInt("guidemisc", "watchdog");
    if (t > 0)
        mWatchdog.start(t * 1000);
}

void Guider::disarmWatchdog()
{
    mWatchdog.stop();   // module thread only (SMAbort)
}

/**
 * @brief Destructor
 */
Guider::~Guider()
{
    // Cleanup (if needed)
}
/**
 * @brief Handle external events from other modules (mainly sequencer)
 *
 * Action buttons (from the UI / sequencer):
 *   calibrate:        Init → Calibration only
 *   guide:            Init → Guide (or Init → Calibration → Guide if no prior calib)
 *   dither:           request a dither on the next guide frame
 *   abortguider:      stop all state machines
 *   resetcalibration: clear calibration data (forces recalibration)
 */
void Guider::onExternalEvent(OST::ExtEvent event)
{
    // === EVENTS FROM SEQUENCER ===

    // When sequencer starts autofocus, request guiding suspension
    // This prevents focus movement from corrupting guidng measurements
    //if (e.type == "suspendguiding" && getModuleName() == e.module)
    //{
    //    logInfo("Guiding suspended by external request (focus in progress)");
    //    mSMGuide.stop();  // Pause the guiding loop
    //    return;
    //}

    // When sequencer finishes autofocus, resume guiding
    // Restart from initialization to redetect guide star and recompute reference
    //if (e.type == "resumeguiding" && getModuleName() == e.module)
    //{
    //    logInfo("Resuming guiding after external suspension (focus completed)");
    //    // Reconnect state machines: Init → Guide
    //    disconnect(&mSMInit,        &QStateMachine::finished, nullptr, nullptr);
    //    disconnect(&mSMCalibration, &QStateMachine::finished, nullptr, nullptr);
    //    connect(&mSMInit,           &QStateMachine::finished, &mSMGuide, &QStateMachine::start);
    //    mSMInit.start();
    //    return;
    //}

    // Live parameter-change tracking for the OST session log: any SV/SA on a
    // persisted (hasProfile) property is a setting the user tweaked mid-session
    // - record its new values with a timestamp. By the time this handler runs,
    // onExternalEventBase has already applied the new value, so only the
    // "after" state is available (the full "before" snapshot is in the
    // session_start record).
    if ((event.ev == OST::ExtEvType::SV || event.ev == OST::ExtEvType::SA) && mSessionLog.isOpen())
    {
        OST::PropertyMulti *prop = getStore().value(event.prpkey);
        if (prop && prop->hasProfile())
        {
            QJsonObject f;
            f["group"] = event.prpkey;
            f["values"] = dumpPropertyValues(prop);
            mSessionLog.write("param_change", f);
        }
    }

    // onExternalEventBase already applied the incoming SV value before this
    // runs, so getBool() below reads exactly what this click just set - a
    // key match alone used to be enough to fire every one of these
    // (setValue()'s return only reflects min/max validity, never false for
    // a plain bool), so re-clicking an action button that a state machine
    // had since set back to true (guide/calibrate's own ongoing-status use
    // of the same element, isDirectBtn's !e.value toggle sending false)
    // re-triggered the action instead of being treated as a no-op.
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "actions")
    {
        if (event.eltkey == "abortguider" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                emit Abort();  // Triggers all state machines to abort state
            }
        }
        if (event.eltkey == "calibrate" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(false, true))
            {
                getProperty(event.prpkey)->setState(OST::Ok, true);
                logInfo("Starting calibration only");
                mSessionLogCalibrateOnly = true;
                openSessionLog();
                // Wire state machines: Init → Calibration (no Guide)
                disconnect(&mSMInit,        &QStateMachine::finished, nullptr, nullptr);
                disconnect(&mSMCalibration, &QStateMachine::finished, nullptr, nullptr);
                connect(&mSMInit,           &QStateMachine::finished, &mSMCalibration, &QStateMachine::start);
                mSMInit.start();
            }
        }
        if (event.eltkey == "guide" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(false, true))
                startGuiding();
        }
        if (event.eltkey == "dither" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(false, true))
            {
                if (mSMGuide.isRunning())
                {
                    mDoDither = true;
                    logInfo("Dither requested - will apply on next guide frame");
                }
                else
                {
                    logWarning("Dither ignored - guiding is not active");
                }
            }
        }
        if (event.eltkey == "resetcalibration" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(false, true))
            {
                getProperty(event.prpkey)->setState(OST::Ok, true);
                logInfo("Resetting calibration data");
                // Clear all calibration values to force recalibration
                getEltFloat("calibrationvalues", "calPulseRA")->setValue(0);
                getEltFloat("calibrationvalues", "calPulseDE")->setValue(0);
                getEltFloat("calibrationvalues", "calPulseN")->setValue(0);
                getEltFloat("calibrationvalues", "calPulseS")->setValue(0);
                getEltFloat("calibrationvalues", "calPulseE")->setValue(0);
                getEltFloat("calibrationvalues", "calPulseW")->setValue(0);
                getEltFloat("calibrationvalues", "ccdOrientation")->setValue(0);
                getEltFloat("calibrationvalues", "calMountDEC")->setValue(0);
                getEltBool("calibrationvalues", "revRA")->setValue(false);
                getEltBool("calibrationvalues", "revDE")->setValue(false, true);
                logInfo("Calibration data reset - recalibration required before guiding");
            }
        }
        if (event.eltkey == "analyse" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(false, true))
                runLogAnalysis();
        }
    }

    // Mount sharing (issue #368): a sequencer self-identifies by writing its
    // own module name here - the inter-module event only ever carries the
    // target's name, never the sender's (OST::ExtEvent, common.h).
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "mountlink")
    {
        if (event.eltkey == "registersequencer")
        {
            QString name = getString(event.prpkey, event.eltkey);
            if (!name.isEmpty())
            {
                mAttachedSequencers[name] = AttachedSequencerState();
                logInfo("Mount sharing: sequencer %1 registered", {name});
                getEltString(event.prpkey, event.eltkey)->setValue("", true);
                // A late joiner must count towards any action already being
                // arbitrated - re-check immediately rather than wait for its
                // first telemetry tick.
                if (mMountActionPending)
                    evaluateMountArbitration();
            }
        }
        if (event.eltkey == "deregistersequencer")
        {
            QString name = getString(event.prpkey, event.eltkey);
            if (!name.isEmpty())
            {
                mAttachedSequencers.remove(name);
                logInfo("Mount sharing: sequencer %1 deregistered", {name});
                getEltString(event.prpkey, event.eltkey)->setValue("", true);
            }
        }
        if (event.eltkey == "sequencerholding")
        {
            QString name = getString(event.prpkey, event.eltkey);
            if (!name.isEmpty())
            {
                if (mAttachedSequencers.contains(name))
                {
                    mAttachedSequencers[name].holding = true;
                    logInfo("Mount sharing: sequencer %1 confirmed holding", {name});
                    evaluateMountArbitration();
                }
                getEltString(event.prpkey, event.eltkey)->setValue("", true);
            }
        }
        if (event.eltkey == "requestdither" || event.eltkey == "requestrecalibration"
                || event.eltkey == "requestsuspend")
        {
            QString name = getString(event.prpkey, event.eltkey);
            if (!name.isEmpty())
            {
                MountAction action = event.eltkey == "requestdither" ? MountAction::Dither
                                     : event.eltkey == "requestrecalibration" ? MountAction::Recalibrate
                                     : MountAction::SuspendForFocus;
                getEltString(event.prpkey, event.eltkey)->setValue("", true);
                requestMountAction(action, name);
            }
        }
    }
}

void Guider::onOtherModuleEvent(OST::EvType ev, QString mod, QString prp, QString elt, QVariant data, int line)
{
    Q_UNUSED(line);

    // Mount sharing (issue #368): keep every attached sequencer's remaining
    // exposure time up to date from telemetry it already broadcasts - no
    // extra query/round trip needed.
    if (!mAttachedSequencers.contains(mod))
        return;

    AttachedSequencerState &st = mAttachedSequencers[mod];

    if (ev == OST::EvType::ee && prp == "progress" && elt == "exposure")
    {
        st.shotProgressPercent = data.toJsonValue().toObject()["e"].toObject()
                                  .value(elt).toObject()["value"].toDouble();
    }
    else if (ev == OST::EvType::gu && prp == "livesequence")
    {
        double dur = data.toJsonValue().toObject()["values"].toObject()["exposure"].toDouble();
        if (dur > 0)
        {
            // A new shot is starting for this sequencer - the previous one
            // just completed, which is exactly what the permissive-mode
            // frame cap (mountsharing.maxwaitframes) counts.
            if (mMountActionPending && st.shotDurationSeconds > 0)
                st.framesSinceRequest++;
            st.shotDurationSeconds = dur;
            st.shotProgressPercent = 0;
        }
    }

    if (mMountActionPending)
        evaluateMountArbitration();
}

void Guider::onInterModuleRequestFailed(const QString &pTargetModule, OST::ExtEvent pEvent)
{
    Q_UNUSED(pEvent);

    // A registered sequencer disappeared without deregistering (crash/unload) -
    // one of our own otherModule*() calls to it just failed to resolve by name.
    if (mAttachedSequencers.remove(pTargetModule))
    {
        logWarning("Mount sharing: sequencer %1 dropped (unreachable)", {pTargetModule});
        if (mMountActionPending)
            evaluateMountArbitration();
    }
}

void Guider::requestMountAction(MountAction action, const QString &requester)
{
    if (mAttachedSequencers.isEmpty())
    {
        // Nothing to coordinate with - perform immediately, same as today.
        mPendingMountAction = action;
        performPendingMountAction();
        return;
    }

    mMountActionPending = true;
    mPendingMountAction = action;
    mAllHoldSent = false;
    mPendingActionElapsed.start();
    for (auto it = mAttachedSequencers.begin(); it != mAttachedSequencers.end(); ++it)
    {
        it.value().holding = false;
        it.value().holdSent = false;
        it.value().framesSinceRequest = 0;
    }
    // The requester asked for this itself, so it is already in a state
    // compatible with the mount moving - shot-boundary timing for dither/
    // recalibration, or simply not exposing at all for a focus-triggered
    // suspend - regardless of what its own last-known exposure telemetry
    // would otherwise suggest. Exclude it from the wait outright rather
    // than rely on that telemetry being current.
    if (mAttachedSequencers.contains(requester))
        mAttachedSequencers[requester].holding = true;

    logInfo("Mount sharing: arbitrating action (requested by %1) across %2 attached sequencer(s)",
            {requester, QString::number(mAttachedSequencers.size())});
    evaluateMountArbitration();
}

void Guider::evaluateMountArbitration()
{
    if (!mMountActionPending)
        return;

    bool   strict       = getBool("mountsharing", "strict");
    int    maxFrames     = getInt("mountsharing", "maxwaitframes");
    double maxMinutes    = getFloat("mountsharing", "maxwaitminutes");
    double graceMinutes  = getFloat("mountsharing", "graceperiodminutes");

    bool allHolding  = true;
    bool allHoldSent = true;
    for (auto it = mAttachedSequencers.begin(); it != mAttachedSequencers.end(); ++it)
    {
        AttachedSequencerState &st = it.value();
        if (st.holding)
            continue;

        // Nothing lost by holding a sequencer that is between shots already,
        // regardless of wait mode.
        bool mustHoldNow = strict || st.remainingSeconds() <= 0;
        if (!strict)
        {
            if (maxFrames > 0 && st.framesSinceRequest >= maxFrames) mustHoldNow = true;
            if (maxMinutes > 0 && mPendingActionElapsed.elapsed() / 60000.0 >= maxMinutes) mustHoldNow = true;
        }

        if (mustHoldNow && !st.holdSent)
        {
            otherModuleSetValue(it.key(), "mountlink", "holdrequested", true);
            st.holdSent = true;
            logInfo("Mount sharing: hold requested on %1", {it.key()});
        }

        allHolding = false;
        if (!st.holdSent)
            allHoldSent = false;
    }

    if (allHoldSent && !mAllHoldSent)
    {
        mAllHoldSent = true;
        mAllHoldSentElapsed.start();
    }

    bool graceExpired = mAllHoldSent && graceMinutes > 0
                        && (mAllHoldSentElapsed.elapsed() / 60000.0) >= graceMinutes;

    if (allHolding || graceExpired)
    {
        if (graceExpired && !allHolding)
            logWarning("Mount sharing: grace period expired, forcing the action without every ack");
        performPendingMountAction();
    }
}

void Guider::performPendingMountAction()
{
    switch (mPendingMountAction)
    {
        case MountAction::Dither:
            if (mSMGuide.isRunning())
            {
                mDoDither = true;
                logInfo("Mount sharing: dither released - applying on next guide frame");
            }
            else
            {
                logWarning("Mount sharing: dither released but guiding is not active, ignored");
            }
            break;

        case MountAction::Recalibrate:
            // Same scope as today's "resetcalibration" action, plus the
            // restart today's callers (sequencer.cpp) used to chain as a
            // second, separate "guide" request right after - that can no
            // longer happen immediately on the caller's side now that the
            // actual clear is delayed behind arbitration, so it belongs
            // here instead, once the clear has actually happened.
            logInfo("Mount sharing: recalibration released - resetting calibration data");
            getEltFloat("calibrationvalues", "calPulseRA")->setValue(0);
            getEltFloat("calibrationvalues", "calPulseDE")->setValue(0);
            getEltFloat("calibrationvalues", "calPulseN")->setValue(0);
            getEltFloat("calibrationvalues", "calPulseS")->setValue(0);
            getEltFloat("calibrationvalues", "calPulseE")->setValue(0);
            getEltFloat("calibrationvalues", "calPulseW")->setValue(0);
            getEltFloat("calibrationvalues", "ccdOrientation")->setValue(0);
            getEltFloat("calibrationvalues", "calMountDEC")->setValue(0);
            getEltBool("calibrationvalues", "revRA")->setValue(false);
            getEltBool("calibrationvalues", "revDE")->setValue(false, true);
            startGuiding();
            break;

        case MountAction::SuspendForFocus:
            logInfo("Mount sharing: guide suspension released - aborting guider");
            emit Abort();
            break;
    }

    // Release every attached sequencer - harmless no-op on one that was
    // never actually sent a hold request (e.g. permissive mode, the slow
    // one that defined the deadline itself).
    for (auto it = mAttachedSequencers.begin(); it != mAttachedSequencers.end(); ++it)
    {
        otherModuleSetValue(it.key(), "mountlink", "holdrequested", false);
        it.value().holding = false;
        it.value().holdSent = false;
        it.value().framesSinceRequest = 0;
    }
    mMountActionPending = false;
    mAllHoldSent = false;
}

void Guider::startGuiding()
{
    getProperty("actions")->setState(OST::Ok, true);
    logInfo("Starting guiding");
    mSessionLogCalibrateOnly = false;
    openSessionLog();

    // If no calibration, must do it first
    if (getFloat("calibrationvalues", "calPulseRA") == 0
            || getFloat("calibrationvalues", "calPulseDE") == 0)
    {
        logInfo("No calibration data found - starting calibration first");
        disconnect(&mSMInit,        &QStateMachine::finished, nullptr, nullptr);
        disconnect(&mSMCalibration, &QStateMachine::finished, nullptr, nullptr);
        connect(&mSMInit,           &QStateMachine::finished, &mSMCalibration, &QStateMachine::start);
        connect(&mSMCalibration,    &QStateMachine::finished, &mSMGuide, &QStateMachine::start);
        mSMInit.start();
    }
    else
    {
        // Wire: Init → Guide (skip Calibration)
        disconnect(&mSMInit,        &QStateMachine::finished, nullptr, nullptr);
        disconnect(&mSMCalibration, &QStateMachine::finished, nullptr, nullptr);
        connect(&mSMInit,           &QStateMachine::finished, &mSMGuide, &QStateMachine::start);
        mSMInit.start();
    }
}

void Guider::onUpdateProperty(INDI::Property property)
{
    if (strcmp(property.getName(), "CCD1") == 0)
    {
        newBLOB(property);
    }
    if (
        (property.getDeviceName() == getString("devices", "guidecamera"))
        &&  (QString(property.getName()) == "CCD_FRAME_RESET")
        &&  (property.getState() == IPS_OK)
    )
    {
        //logInfo("FrameResetDone");
        emit FrameResetDone();
    }
    // Issue #294 - mPulseDECfinished/mPulseRAfinished are also written
    // from SMRequestPulses() (main thread, when arming a new pulse) and
    // read together right below; setting one and checking both is
    // deferred as one step onto the main thread instead of touching them
    // directly from here, closing that cross-thread plain-bool race.
    if (
        (property.getDeviceName() == getString("devices", "guidest4")) &&
        (QString(property.getName())   == "TELESCOPE_TIMED_GUIDE_NS") &&
        (property.getState()  == IPS_IDLE)

    )
    {
        invokeOnMainThread([this]()
        {
            mPulseDECfinished = true;
            if (mPulseRAfinished && mPulseDECfinished)
                emit PulsesDone();
        });
    }

    if (
        (property.getDeviceName() == getString("devices", "guidest4")) &&
        (QString(property.getName())  == "TELESCOPE_TIMED_GUIDE_WE") &&
        (property.getState()  == IPS_IDLE)

    )
    {
        invokeOnMainThread([this]()
        {
            mPulseRAfinished = true;
            if (mPulseRAfinished && mPulseDECfinished)
                emit PulsesDone();
        });
    }
}

void Guider::newBLOB(INDI::PropertyBlob pblob)
{
    // Only consume a frame we actually asked for: ignore stray/late BLOBs
    // (e.g. one arriving after an abort, or from another module sharing the
    // camera) so they can't advance a state machine unexpectedly.
    if (QString(pblob.getDeviceName()) != getString("devices", "guidecamera"))
        return;

    // Issue #294 - mExpectingFrame is also written from
    // SMRequestExposure()/SMAbort() (main thread); read-and-clear it as
    // one step there instead of touching it directly from this (INDI)
    // thread, same reasoning as focus.cpp/sequencer.cpp's own newBLOB()
    // guards. The heavy decode below still runs on this thread.
    bool expecting = invokeOnMainThreadBlocking<bool>([this]()
    {
        bool was = mExpectingFrame;
        mExpectingFrame = false;
        return was;
    });
    if (!expecting)
        return;

    loadImageFromBlob(pblob, 64);

    emit ExposureDone();
}

void Guider::buildInitStateMachines(void)
{
    /* Initialization statemachine = SMInit */

    auto *Abort = new QState();
    auto *Init  = new QState();
    auto *End   = new QFinalState();

    auto *InitInit             = new QState(Init);
    auto *RequestFrameReset    = new QState(Init);
    auto *WaitFrameReset       = new QState(Init);
    auto *RequestFirstExposure = new QState(Init);
    auto *WaitFirstExposure    = new QState(Init);
    auto *FindStarsFirst       = new QState(Init);
    auto *ComputeFirst         = new QState(Init);

    connect(InitInit, &QState::entered, this, &Guider::SMInitInit);
    connect(RequestFrameReset, &QState::entered, this, &Guider::SMRequestFrameReset);
    connect(RequestFirstExposure, &QState::entered, this, &Guider::SMRequestExposure);
    connect(FindStarsFirst, &QState::entered, this, &Guider::SMFindStars);
    connect(ComputeFirst, &QState::entered, this, &Guider::SMComputeFirst);
    connect(Abort,               &QState::entered, this, &Guider::SMAbort);

    Init->                addTransition(this, &Guider::Abort, Abort);
    Abort->               addTransition(this, &Guider::AbortDone, End);
    InitInit->            addTransition(this, &Guider::InitDone, RequestFrameReset);
    RequestFrameReset->   addTransition(this, &Guider::RequestFrameResetDone, WaitFrameReset);
    WaitFrameReset->      addTransition(this, &Guider::FrameResetDone, RequestFirstExposure);
    RequestFirstExposure->addTransition(this, &Guider::RequestExposureDone, WaitFirstExposure);
    WaitFirstExposure->   addTransition(this, &Guider::ExposureDone, FindStarsFirst);
    FindStarsFirst->      addTransition(this, &Guider::FindStarsDone, ComputeFirst);
    ComputeFirst->        addTransition(this, &Guider::ComputeFirstDone, End);

    Init->setInitialState(InitInit);

    mSMInit.addState(Init);
    mSMInit.addState(Abort);
    mSMInit.addState(End);
    mSMInit.setInitialState(Init);


}
void Guider::buildCalStateMachines(void)
{

    auto *Abort = new QState();
    auto *Cal  = new QState();
    auto *End   = new QFinalState();

    auto *InitCal             = new QState(Cal);
    auto *RequestCalPulses    = new QState(Cal);
    auto *WaitCalPulses       = new QState(Cal);
    auto *RequestCalExposure  = new QState(Cal);
    auto *WaitCalExposure     = new QState(Cal);
    auto *FindStarsCal        = new QState(Cal);
    auto *ComputeCal          = new QState(Cal);

    connect(InitCal, &QState::entered, this, &Guider::SMInitCal);
    connect(RequestCalExposure, &QState::entered, this, &Guider::SMRequestExposure);
    connect(FindStarsCal, &QState::entered, this, &Guider::SMFindStars);
    connect(ComputeCal, &QState::entered, this, &Guider::SMComputeCal);
    connect(RequestCalPulses,    &QState::entered, this, &Guider::SMRequestPulses);
    connect(Abort,               &QState::entered, this, &Guider::SMAbort);

    Cal->                 addTransition(this, &Guider::Abort, Abort);
    Abort->               addTransition(this, &Guider::AbortDone, End);
    InitCal->             addTransition(this, &Guider::InitCalDone, RequestCalPulses);

    RequestCalPulses->    addTransition(this, &Guider::RequestPulsesDone, WaitCalPulses);
    WaitCalPulses->       addTransition(this, &Guider::PulsesDone, RequestCalExposure);
    RequestCalExposure->  addTransition(this, &Guider::RequestExposureDone, WaitCalExposure);
    WaitCalExposure->     addTransition(this, &Guider::ExposureDone, FindStarsCal);
    FindStarsCal->        addTransition(this, &Guider::FindStarsDone, ComputeCal);
    ComputeCal->          addTransition(this, &Guider::ComputeCalDone, RequestCalPulses);
    ComputeCal->          addTransition(this, &Guider::CalibrationDone, End);


    Cal->setInitialState(InitCal);

    mSMCalibration.addState(Cal);
    mSMCalibration.addState(Abort);
    mSMCalibration.addState(End);
    mSMCalibration.setInitialState(Cal);


}
void Guider::buildGuideStateMachines(void)
{

    auto *Abort = new QState();
    auto *Guide  = new QState();
    auto *End   = new QFinalState();

    auto *InitGuide              = new QState(Guide);
    auto *RequestGuideExposure   = new QState(Guide);
    auto *WaitGuideExposure      = new QState(Guide);
    auto *FindStarsGuide         = new QState(Guide);
    auto *ComputeGuide           = new QState(Guide);
    auto *RequestGuidePulses     = new QState(Guide);
    auto *WaitGuidePulses        = new QState(Guide);
    // Dither branch: send dither pulses then rebuild reference before resuming
    auto *RequestDitherPulses    = new QState(Guide);
    auto *WaitDitherPulses       = new QState(Guide);
    auto *RequestRefExposure     = new QState(Guide);
    auto *WaitRefExposure        = new QState(Guide);
    auto *FindStarsRef           = new QState(Guide);
    auto *ComputeNewRef          = new QState(Guide);

    connect(InitGuide,            &QState::entered, this, &Guider::SMInitGuide);
    connect(RequestGuideExposure, &QState::entered, this, &Guider::SMRequestExposure);
    connect(FindStarsGuide,       &QState::entered, this, &Guider::SMFindStars);
    connect(ComputeGuide,         &QState::entered, this, &Guider::SMComputeGuide);
    connect(RequestGuidePulses,   &QState::entered, this, &Guider::SMRequestPulses);
    connect(RequestDitherPulses,  &QState::entered, this, &Guider::SMRequestPulses);
    connect(RequestRefExposure,   &QState::entered, this, &Guider::SMRequestExposure);
    connect(FindStarsRef,         &QState::entered, this, &Guider::SMFindStars);
    connect(ComputeNewRef,        &QState::entered, this, &Guider::SMComputeFirst);
    connect(Abort,                &QState::entered, this, &Guider::SMAbort);

    Guide->                  addTransition(this, &Guider::Abort,              Abort);
    Abort->                  addTransition(this, &Guider::AbortDone,          End);
    InitGuide->              addTransition(this, &Guider::InitGuideDone,      RequestGuideExposure);

    // Normal guiding loop
    RequestGuideExposure->   addTransition(this, &Guider::RequestExposureDone, WaitGuideExposure);
    WaitGuideExposure->      addTransition(this, &Guider::ExposureDone,        FindStarsGuide);
    FindStarsGuide->         addTransition(this, &Guider::FindStarsDone,       ComputeGuide);
    ComputeGuide->           addTransition(this, &Guider::ComputeGuideDone,    RequestGuidePulses);
    RequestGuidePulses->     addTransition(this, &Guider::RequestPulsesDone,   WaitGuidePulses);
    RequestGuidePulses->     addTransition(this, &Guider::PulsesDone,          RequestGuideExposure);
    WaitGuidePulses->        addTransition(this, &Guider::PulsesDone,          RequestGuideExposure);

    // Dither branch: triggered by DitherNow from ComputeGuide
    ComputeGuide->           addTransition(this, &Guider::DitherNow,           RequestDitherPulses);
    RequestDitherPulses->    addTransition(this, &Guider::RequestPulsesDone,   WaitDitherPulses);
    RequestDitherPulses->    addTransition(this, &Guider::PulsesDone,          RequestRefExposure);
    WaitDitherPulses->       addTransition(this, &Guider::PulsesDone,          RequestRefExposure);
    RequestRefExposure->     addTransition(this, &Guider::RequestExposureDone, WaitRefExposure);
    WaitRefExposure->        addTransition(this, &Guider::ExposureDone,        FindStarsRef);
    FindStarsRef->           addTransition(this, &Guider::FindStarsDone,       ComputeNewRef);
    ComputeNewRef->          addTransition(this, &Guider::ComputeFirstDone,    InitGuide);

    Guide->setInitialState(InitGuide);

    mSMGuide.addState(Guide);
    mSMGuide.addState(Abort);
    mSMGuide.addState(End);
    mSMGuide.setInitialState(Guide);


}
/**
 * @brief PHASE 1: Initialization - Connect to devices and capture reference stars
 *
 * Steps:
 *  1. Connect to camera (CCD) and guider mount device via INDI
 *  2. Configure camera (BLOB mode, direct access, frame reset)
 *  3. Query mount position (RA, DEC) for compensation calculations
 *  4. Query pier side (West/East) for CCD orientation determination
 *  5. Clear history grids (drift and guiding)
 *
 * After this handler completes, SMInit transitions to SMRequestFrameReset
 * which will trigger a CCD exposure to capture the reference star field.
 */
void Guider::SMInitInit()
{
    setStateEvent(OST::Busy, "init", "intialisation", "Guider initialize");
    // Connect camera device (required)
    if (connectDevice(getString("devices", "guidecamera")))
    {
        // Initialize INDI connection
        connectIndi();

        // Connect both required devices
        connectDevice(getString("devices", "guidecamera"));        // CCD camera
        connectDevice(getString("devices", "guidest4"));         // Guider mount interface

        // Configure CCD for image streaming
        setBLOBMode(B_ALSO, getString("devices", "guidecamera").toStdString().c_str(), nullptr);  // Receive BLOBs
        enableDirectBlobAccess(getString("devices", "guidecamera").toStdString().c_str(), nullptr); // Direct access
        frameReset(getString("devices", "guidecamera"));  // Reset frame to clear any previous capture
        setFocalLengthAndDiameter(); // Mandatory for simulators to work


        // For simulator, speed up exposure time
        if (getString("devices", "guidecamera") == "CCD Simulator")
        {
            //sendModNewNumber(getString("devices", "guidecamera"), "SIMULATOR_SETTINGS", "SIM_TIME_FACTOR", 0.01);
        }

        // Set UI state to "busy"
        getProperty("actions")->setState(OST::Busy, true);

        // Clear history from previous sessions
        getProperty("drift")->clearGrid();
        getProperty("guiding")->clearGrid();
    }
    else
    {
        // Failed to connect camera
        getProperty("actions")->setState(OST::Error, true);
        setStateEvent(OST::Error, "error", "devicefailed", "camera failed");
        logError("Failed to connect camera device");
        emit Abort();
        return;
    }

    // === Query Mount Position (for DEC compensation) ===

    // Get current DEC (critical for RA pulse compensation)
    // At DEC=90° (north pole), RA pulses are ineffective (cos(90°)=0)
    // At DEC=0° (equator), RA pulses are full strength (cos(0°)=1)
    if (!getModNumber(getString("devices", "guidest4"), "EQUATORIAL_EOD_COORD", "DEC", mMountDEC))
    {
        logError("Failed to read mount DEC position");
        setStateEvent(OST::Error, "error", "devicefailed", "mount failed");
        emit Abort();
        return;
    }

    // Get current RA (stored but not currently used in compensation)
    if (!getModNumber(getString("devices", "guidest4"), "EQUATORIAL_EOD_COORD", "RA", mMountRA))
    {
        logError("Failed to read mount RA position");
        setStateEvent(OST::Error, "error", "devicefailed", "mount failed");
        emit Abort();
        return;
    }

    // Get pier side (West or East of pier). Optional: only the
    // enablepiersidereverse feature uses it (off by default), and fork / alt-az
    // mounts don't expose TELESCOPE_PIER_SIDE. A read failure is not fatal -
    // keep the previous value and carry on (do NOT hang init here).
    if (!getModSwitch(getString("devices", "guidest4"), "TELESCOPE_PIER_SIDE", "PIER_WEST", mMountPointingWest))
    {
        logWarning("Could not read mount pier side - pier-side reversal disabled for this session");
    }

    logInfo(QString("Mount position: RA=%1, DEC=%2, Pier=%3")
            .arg(mMountRA, 0, 'f', 1)
            .arg(mMountDEC, 0, 'f', 1)
            .arg(mMountPointingWest ? "West" : "East"));

    // Initialization complete - transition to exposure
    setStateEvent(OST::Busy, "initdone", "intialized", "Guider initialized");
    emit InitDone();
}
/**
 * @brief PHASE 2: Calibration initialization - Prepare for pulse measurement
 *
 * Calibration workflow:
 *  - Send test pulse N (1000ms) → measure drift → store N offset
 *  - Send test pulse S (1000ms) → measure drift → store S offset
 *  - Send test pulse E (1000ms) → measure drift → store E offset
 *  - Send test pulse W (1000ms) → measure drift → store W offset
 *  - Repeat for 2 iterations (parameter: calsteps)
 *
 * Results stored in calibrationvalues:
 *  calPulseN, calPulseS, calPulseE, calPulseW = pixels moved per ms of pulse
 *  These are used to convert pixel drift → pulse duration in guiding phase
 *
 * This handler initializes counters and seeds the per-pulse reference
 * (mPrevStars) from the initialization phase's star field.
 */
// Clear every action button, then light the one that is now running (same
// pattern blindpec factored into its own setActionRunning() - issue #265).
void Guider::setActionRunning(const QString &running)
{
    getEltBool("actions", "calibrate")->setValue(false, false);
    getEltBool("actions", "abortguider")->setValue(false, false);
    getEltBool("actions", "guide")->setValue(false, false);
    getEltBool("actions", "resetcalibration")->setValue(false, false);
    if (!running.isEmpty())
        getEltBool("actions", running)->setValue(true, true);
}

void Guider::SMInitCal()
{
    setStateEvent(OST::Busy, "initcal", "initcal", "init calibration start");
    logInfo("Initializing calibration sequence");
    setActionRunning("calibrate");

    // Reset calibration loop counters
    mCalState = 0;   // Calibration phase (0-2)
    mCalStep = 0;    // Pulse direction counter (0-7 for 4 directions × 2 iterations)
    mCalAwaitingKick = false;
    mCalRetry = 0;
    getEltLight("calibrationvalues", "calqual")->setValue(OST::Idle, true);

    // Clear previous calibration results
    mCalPulseRA = 0;
    mCalPulseDEC = 0;
    mCalPulseN = 0;  // filled by calibration
    mCalPulseS = 0;
    mCalPulseE = 0;
    mCalPulseW = 0;
    for (int i = 0; i < 4; i++) mCalPassMean[i][0] = mCalPassMean[i][1] = 0;

    // Update UI with current (empty) calibration values
    getEltFloat("calibrationvalues", "calPulseRA")->setValue(mCalPulseRA);
    getEltFloat("calibrationvalues", "calPulseDE")->setValue(mCalPulseDEC);
    getEltFloat("calibrationvalues", "calPulseN")->setValue(mCalPulseN);
    getEltFloat("calibrationvalues", "calPulseS")->setValue(mCalPulseS);
    getEltFloat("calibrationvalues", "calPulseE")->setValue(mCalPulseE);
    getEltFloat("calibrationvalues", "calPulseW")->setValue(mCalPulseW, true);

    // Store current pier side at calibration time (for future pier-side compensation)
    // True = West, False = East
    mCalMountPointingWest = mMountPointingWest;
    getEltBool("calibrationvalues", "calPier")->setValue(mCalMountPointingWest, true);

    // Reset pulse tracking (used in SMRequestPulses)
    mPulseN = 0;
    mPulseS = 0;
    mPulseE = 0;
    mPulseW = getInt("calParams", "pulse");  // Load calibration pulse duration (default 1000ms)

    // The per-pulse increment is measured against the previous calibration
    // frame; seed it with the initialization reference.
    mPrevStars = mStarsFirst;
    mDxPrev = 0;
    mDyPrev = 0;
    mDxFirst = 0;
    mDyFirst = 0;

    // Clear per-axis drift accumulators used for the pulse-rate calculation
    mDxvector.clear();
    mDyvector.clear();

    // Reset flags
    mItt = 0;
    mPulseDECfinished = true;   // Mark pulses as done (ready for next)
    mPulseRAfinished = true;

    logInfo("Calibration ready - sending test pulses");
    emit InitCalDone();
    setStateEvent(OST::Busy, "initcal", "initcaldone", "init calibration done");

}
/**
 * @brief PHASE 3: Guiding initialization - Load calibration and setup DEC compensation
 *
 * CRITICAL COMPENSATION: RA pulses must be scaled by cos(mount_DEC)
 *
 * Why?
 * - At equator (DEC=0°): RA and DEC axes are orthogonal, pulses work 1:1
 * - At high latitude (DEC=60°): RA lines converge, need cos(60°)=0.5 scaling
 * - At pole (DEC=90°): RA lines are parallel, RA pulses have NO effect (cos(90°)=0)
 *
 * Example: Telescope at DEC=+45° (mid-north)
 *  - Calibration measured: East pulse = 100 px/sec
 *  - Current DEC = +45°
 *  - cos(45°) = 0.707
 *  - Compensated East = 100 × 0.707 = 70.7 px/sec
 *  - If measured drift = 1 pixel RA, send pulse = 1 / 70.7 = 14.1 ms (not 10 ms)
 *
 * This compensation is essential for multi-latitude observation sites!
 */
void Guider::SMInitGuide()
{
    setStateEvent(OST::Busy, "guiding", "startguiding", "startguiding");
    setActionRunning("guide");

    // Clear drift history from calibration phase
    getProperty("drift")->clearGrid();
    getProperty("guiding")->clearGrid();

    // Reset DEC backlash compensation state for this new guiding session
    mLastDecDir          = 0;
    mDecBacklashLearning = false;
    mConsecutiveMatchFail = 0;
    // mStarsFirst is the fresh reference (just set by calibration or SMComputeFirst);
    // drift vs it starts at zero.
    mDxFirst = 0;
    mDyFirst = 0;
    mIntRA = 0;
    mIntDE = 0;
    mIntRAsat = false;
    mIntDEsat = false;
    mDecHistory = 0;
    mFirstGuideFrame = true;   // settle: no correction on the first frame

    // Set grid limits to match RMS buffer size for consistent visualization
    int rmsOver = getInt("guidemisc", "rmsOver");
    getProperty("drift")->setGridLimit(rmsOver);
    getProperty("guiding")->setGridLimit(rmsOver);
    logInfo("Grid limits set to %1 frames (rmsOver parameter)", {QString::number(rmsOver)});

    // Load calibration results from database
    mCalPulseRA  = getFloat("calibrationvalues", "calPulseRA");
    mCalPulseDEC = getFloat("calibrationvalues", "calPulseDE");
    mCalCcdOrientation = getFloat("calibrationvalues", "ccdOrientation") * PI / 180.0;  // Convert degrees to radians
    mCalMountDEC = getFloat("calibrationvalues", "calMountDEC");  // DEC at calibration time

    // Load and apply stored correction reversals from calibration
    bool storedRevRA = getBool("calibrationvalues", "revRA");
    bool storedRevDE = getBool("calibrationvalues", "revDE");
    getEltBool("revCorrections", "revRA")->setValue(storedRevRA);
    getEltBool("revCorrections", "revDE")->setValue(storedRevDE, true);
    logInfo("Applied stored corrections from calibration: revRA=%1, revDE=%2", {QString(storedRevRA ? "true" : "false"),
            QString(storedRevDE ? "true" : "false")
                                                                               });

    // Get CURRENT mount DEC (may differ from calibration time!)
    // This is needed because target position may have changed since calibration
    if (!getModNumber(getString("devices", "guidest4"), "EQUATORIAL_EOD_COORD", "DEC", mMountDEC))
    {
        logWarning("Could not read mount DEC, assuming DEC=0 (use with caution at high latitudes!)");
        mMountDEC = 0;  // Fallback - assumes equator
    }

    // Show calibration reference information
    logInfo("Calibration performed at DEC: %1°", {QString::number(mCalMountDEC, 'f', 1)});
    logInfo("Current target DEC: %1°", {QString::number(mMountDEC, 'f', 1)});

    // === PIER SIDE COMPENSATION CHECK ===

    // Re-read current pier side from mount (may have flipped since initialization)
    bool currentPierWest = mMountPointingWest;
    if (!getModSwitch(getString("devices", "guidest4"), "TELESCOPE_PIER_SIDE", "PIER_WEST", currentPierWest))
    {
        logWarning("Could not read current pier side position");
    }

    // Check if pier side has changed since calibration
    bool enablePierSideReverse = getBool("guideadvanced", "enablepiersidereverse");
    bool calibrationPierWest = getBool("calibrationvalues", "calPier");

    if (enablePierSideReverse)
    {
        if (currentPierWest != calibrationPierWest)
        {
            // Pier side has flipped - invert RA/DEC corrections
            logInfo("Pier side calibration differs from actual position, reversing RA/DEC");

            // Read current correction states
            bool revRA = getBool("revCorrections", "revRA");
            bool revDE = getBool("revCorrections", "revDE");

            // Invert them
            revRA = !revRA;
            revDE = !revDE;

            // Write inverted values back
            getEltBool("revCorrections", "revRA")->setValue(revRA);
            getEltBool("revCorrections", "revDE")->setValue(revDE, true);

            logInfo("RA reverse: %1, DEC reverse: %2", {QString(revRA ? "true" : "false"), QString(revDE ? "true" : "false")});
        }
        else
        {
            // Pier side matches calibration - leave corrections as they are
            // (no action needed)
        }
    }

    // === DEC COMPENSATION (most critical code!) ===

    logInfo("Starting guiding session");
    logInfo("Current DEC: %1", {QString::number(mMountDEC, 'f', 1) + "°"});

    // Calculate compensation factor: cos(DEC in radians)
    // This scales RA pulses for current latitude
    double currentDecCompensation = cos(mMountDEC * PI / 180.0);

    // mCalPulseRA is the equatorial RA rate (R_meas * cos(calDEC), see
    // SMComputeCal). The rate needed at the current declination is
    // R_equatorial / cos(curDEC).
    double decDiv = qMax(currentDecCompensation, 0.05);   // guard near the pole
    logInfo("RA compensation factor: 1/%1 (1/cos(%2 deg))", {QString::number(decDiv, 'f', 3), QString::number(mMountDEC, 'f', 1)});
    logInfo("Guide rates: RA equatorial=%1 ms/px -> at curDEC %2 ms/px  |  DEC=%3 ms/px  (calDEC=%4)",
    {
        QString::number(mCalPulseRA, 'f', 1),
        QString::number(mCalPulseRA / decDiv, 'f', 1),
        QString::number(mCalPulseDEC, 'f', 1),
        QString::number(mCalMountDEC, 'f', 1)
    });

    // Clear RMS drift history from previous guiding sessions
    // These will accumulate as new measurements come in
    mDRAvector.clear();
    mDDEvector.clear();

    mDoDither = false;

    // TEST AID (guidemisc/simflip): the INDI CCD Simulator doesn't rotate its
    // field with TELESCOPE_PIER_SIDE, so meridian-flip handling can't be tested
    // end to end. A meridian flip's effect on the guider is that the drift ->
    // RA/DEC mapping rotates 180 deg (adding PI to the calibration angle, which
    // is exactly revRA = revDE = -1). Simulate that here: with simflip set,
    // guiding should run away UNLESS both reverse flags are on - that verifies
    // the "flip both rev bits" handling.
    if (getBool("guidemisc", "simflip"))
    {
        mCalCcdOrientation += PI;
        logWarning("SIM: calibration angle rotated 180 deg (meridian-flip test aid) - expect to need revRA+revDE");
    }

    logInfo("Guide start: ccdOrientation=%1 deg  revRA=%2 revDE=%3",
    {
        QString::number(mCalCcdOrientation * 180.0 / PI, 'f', 1),
        QString(getBool("revCorrections", "revRA") ? "on" : "off"),
        QString(getBool("revCorrections", "revDE") ? "on" : "off")
    });

    openGuideLog();

    emit InitGuideDone();
    setStateEvent(OST::Busy, "initguidedone", "initguidedone", "init guide done");

}

// ======================================================================
//  PHD2-format GuideLog (see libs/phd2guidelog.h) - unlike BlindPEC this
//  module guides both axes, so DEC columns carry real data.
// ======================================================================
void Guider::openGuideLog()
{
    const double xAngle = mCalCcdOrientation * 180.0 / PI;
    const double decDiv = qMax(cos(mMountDEC * PI / 180.0), 0.05);
    const double calPulseRACompensated = (decDiv > 1e-6) ? mCalPulseRA / decDiv : 0.0;
    const double xRate = (calPulseRACompensated > 1e-6) ? 1000.0 / calPulseRACompensated : 0.0;
    const double yRate = (mCalPulseDEC > 1e-6) ? 1000.0 / mCalPulseDEC : 0.0;
    const int    pulsemin = getInt("guidebasic", "pulsemin");

    PHD2GuideLog::HeaderInfo h;
    h.equipmentProfile   = "Guider";
    h.pixelScaleArcsecPerPx = getSampling();
    h.exposureMs          = qRound(getFloat("parms", "exposure") * 1000.0);
    h.xAngleDeg           = xAngle;
    h.xRateArcsecS        = xRate;
    h.yAngleDeg           = xAngle - 90.0;
    h.yRateArcsecS        = yRate;
    h.minMoveX            = (calPulseRACompensated > 1e-6) ? pulsemin / calPulseRACompensated : 0.0;
    h.minMoveY            = (mCalPulseDEC > 1e-6) ? pulsemin / mCalPulseDEC : 0.0;
    h.xGuideAlgorithm     = "PI";
    h.yGuideAlgorithm     = getBool("decguidealgo", "hysteresis") ? "Hysteresis" : "PI";
    h.maxRaDurationMs     = getInt("guidebasic", "pulsemax");
    h.maxDecDurationMs    = getInt("guidebasic", "pulsemax");
    h.decGuideMode        = "On";
    h.raGuideSpeedArcsecS = xRate;
    h.mountRAHours        = mMountRA;
    h.mountDECDeg         = mMountDEC;

    mGuideLog.open(getWebroot() + "/" + getModuleName(), "PHD2_GuideLog", h);
    if (mGuideLog.isOpen())
        logInfo("PHD2 GuideLog: %1", {mGuideLog.fileName()});
    else
        logWarning("Could not open GuideLog in %1 - PHD2-format logging disabled", {getWebroot() + "/" + getModuleName()});
}

void Guider::writeGuideLogRow(double driftRA, double driftDE, double driftRAeff, double driftDEeff,
                               int revRA, int revDE)
{
    // PHD sign convention here: positive RARawDistance <=> a West pulse,
    // positive DECRawDistance <=> a South pulse. The control loop above
    // picks East/North when revRA*drift or revDE*drift is positive, so RA
    // needs the sign flipped to match; DEC already comes out right.
    PHD2GuideLog::Row r;
    r.dx               = mDxFirst;
    r.dy               = mDyFirst;
    r.raRawDistance    = -revRA * driftRA;
    r.raGuideDistance  = -revRA * driftRAeff;
    r.decRawDistance   = revDE * driftDE;
    r.decGuideDistance = revDE * driftDEeff;
    r.raDurationMs     = (mPulseW > 0) ? mPulseW : (mPulseE > 0) ? mPulseE : 0;
    r.raDirection      = (mPulseW > 0) ? "W" : (mPulseE > 0) ? "E" : "";
    r.decDurationMs    = (mPulseS > 0) ? mPulseS : (mPulseN > 0) ? mPulseN : 0;
    r.decDirection     = (mPulseS > 0) ? "S" : (mPulseN > 0) ? "N" : "";
    r.snr              = _image->getStats().SNR;

    mGuideLog.writeRow(r);

    if (mSessionLog.isOpen())
    {
        QJsonObject f;
        f["dx"] = r.dx;
        f["dy"] = r.dy;
        f["raRawDistance"] = r.raRawDistance;
        f["decRawDistance"] = r.decRawDistance;
        f["raGuideDistance"] = r.raGuideDistance;
        f["decGuideDistance"] = r.decGuideDistance;
        f["raDurationMs"] = r.raDurationMs;
        f["raDirection"] = r.raDirection;
        f["decDurationMs"] = r.decDurationMs;
        f["decDirection"] = r.decDirection;
        f["snr"] = r.snr;
        // Extra internal state PHD2's format has no room for - the whole
        // point of this log, e.g. to judge whether the PI integral is
        // winding up during a DEC backlash dead zone.
        f["intRA"] = mIntRA;
        f["intDE"] = mIntDE;
        f["intRAsat"] = mIntRAsat;
        f["intDEsat"] = mIntDEsat;
        f["decBacklashLearning"] = mDecBacklashLearning;
        f["decBacklashCompensationMs"] = static_cast<int>(getInt("backlash", "amount"));
        mSessionLog.write("guide_frame", f);
    }
}

void Guider::closeGuideLog()
{
    mGuideLog.close();
}

void Guider::openSessionLog()
{
    if (!getBool("sessionlog", "enable"))
        return;
    mSessionLog.open(getWebroot() + "/" + getModuleName(), "OST_GuideLog");
    if (!mSessionLog.isOpen())
    {
        logWarning("Could not open OST session log in %1", {getWebroot() + "/" + getModuleName()});
        return;
    }
    logInfo("OST session log: %1", {mSessionLog.fileName()});
    logSessionParams();
}

void Guider::closeSessionLog()
{
    if (!mSessionLog.isOpen())
        return;
    mSessionLog.write("session_end", QJsonObject());
    mSessionLog.close();
}

void Guider::logSessionParams()
{
    if (!mSessionLog.isOpen())
        return;
    QJsonObject params;
    QMap<QString, OST::PropertyMulti *> store = getStore();
    for (const QString &key : store.keys())
    {
        if (store[key]->hasProfile())
            params[key] = dumpPropertyValues(store[key]);
    }
    QJsonObject f;
    f["params"] = params;
    mSessionLog.write("session_start", f);
}

void Guider::runLogAnalysis()
{
    const double maxPeriodFraction = getFloat("analysisparms", "maxwindowpercentage");
    const PHD2LogAnalyzer::Result r = PHD2LogAnalyzer::Analyze(mGuideLog.fileName(), 5, maxPeriodFraction);
    if (!r.ok)
    {
        logWarning("Guide log analysis: %1", {r.error});
        return;
    }

    logInfo("Guide log analysis (%1 frames): RMS RA=%2px (%3\") DEC=%4px (%5\") Total=%6px (%7\") | "
            "peak RA=%8px DEC=%9px | drift RA=%10px/min DEC=%11px/min | elongation=%12 | polar align error=%13'",
    {
        QString::number(r.frameCount),
        QString::number(r.rmsRaPx, 'f', 2), QString::number(r.rmsRaPx * r.pixelScaleArcsecPerPx, 'f', 2),
        QString::number(r.rmsDecPx, 'f', 2), QString::number(r.rmsDecPx * r.pixelScaleArcsecPerPx, 'f', 2),
        QString::number(r.rmsTotalPx, 'f', 2), QString::number(r.rmsTotalPx * r.pixelScaleArcsecPerPx, 'f', 2),
        QString::number(r.peakRaPx, 'f', 2), QString::number(r.peakDecPx, 'f', 2),
        QString::number(r.driftRaPxPerMin, 'f', 3), QString::number(r.driftDecPxPerMin, 'f', 3),
        QString::number(r.elongation, 'f', 2),
        r.polarAlignErrArcmin > 0 ? QString::number(r.polarAlignErrArcmin, 'f', 1) : "N/A"
    });

    for (const auto &p : r.topPeriods)
        logInfo("Guide log analysis: RA periodic error - period=%1s amplitude=%2px (%3\")",
    {
        QString::number(p.periodS, 'f', 1), QString::number(p.amplitudePx, 'f', 3),
        QString::number(p.amplitudePx * r.pixelScaleArcsecPerPx, 'f', 2)
    });

    // Scalar summary for the front-end - same numbers as the logInfo above,
    // as a property so the UI can show them without scraping the log.
    // setValue()'s single-arg overload defaults emitEvent to TRUE (see
    // elementtemplate.h) - every call below needs the explicit "false" or
    // each one fires its own "ea", not just the last/signaling one as
    // intended.
    getEltInt("analysis", "frames")->setValue(r.frameCount, false);
    getEltInt("analysis", "duration")->setValue(qRound(r.durationS), false);
    getEltFloat("analysis", "pixelScale")->setValue(r.pixelScaleArcsecPerPx, false);
    getEltFloat("analysis", "rmsRA")->setValue(r.rmsRaPx, false);
    getEltFloat("analysis", "rmsDEC")->setValue(r.rmsDecPx, false);
    getEltFloat("analysis", "rmsTotal")->setValue(r.rmsTotalPx, false);
    getEltFloat("analysis", "peakRA")->setValue(r.peakRaPx, false);
    getEltFloat("analysis", "peakDEC")->setValue(r.peakDecPx, false);
    getEltFloat("analysis", "elongation")->setValue(r.elongation, false);
    getEltFloat("analysis", "driftRA")->setValue(r.driftRaPxPerMin, false);
    getEltFloat("analysis", "driftDEC")->setValue(r.driftDecPxPerMin, false);
    getEltFloat("analysis", "polarAlignErr")->setValue(r.polarAlignErrArcmin, true);

    // Top periods, same data as the logInfo loop above but as a small grid
    // so the UI can show it as a table. Amplitude in arcsec here (unlike
    // the px-based Peak struct) - raw pixels aren't meaningful across
    // different setups/pixel scales.
    //
    // Pushed silently, one row at a time, then a single emitAll() - pushing
    // non-silently here would fire one "ea" per setValue(..., true) PLUS one
    // "gc" per push(), i.e. ~2 websocket messages per point (hundreds of
    // points on a long session): a message flood that stutters the UI for
    // no benefit, since nothing needs to render mid-build anyway (Gilles,
    // 2026-10-20: "tu envoies le graphe avec des ea, autant que de lignes -
    // c'est la mort de l'ui"). Every setValue() below needs the explicit
    // "false" - the single-arg overload defaults emitEvent to true.
    getProperty("peaks")->clearGrid();
    getProperty("peaks")->setGridLimit((int)r.topPeriods.size());
    for (const auto &p : r.topPeriods)
    {
        getEltFloat("peaks", "period")->setValue(p.periodS, false);
        getEltFloat("peaks", "amplitude")->setValue(p.amplitudePx * r.pixelScaleArcsecPerPx, false);
        getProperty("peaks")->push(true);
    }
    getProperty("peaks")->emitAll();

    // Full spectrum for the front-end graph - replaces the previous one each
    // time "analyse" is clicked, it is a snapshot, not a running series.
    // Raw and corrected share the grid, told apart by the "series" column
    // (SXY graph type - see libs/phd2loganalyzer.h's own doc comment).
    // Amplitude in arcsec, same reasoning as peaks above. Silent push +
    // single emitAll() at the end, same reasoning as peaks above too - this
    // one can run into the hundreds of rows, so it matters even more here.
    getProperty("spectrum")->clearGrid();
    getProperty("spectrum")->setGridLimit((int)(r.spectrumRaw.size() + r.spectrumCorrected.size()));
    for (const auto &p : r.spectrumRaw)
    {
        getEltString("spectrum", "series")->setValue("raw", false);
        getEltFloat("spectrum", "period")->setValue(p.periodS, false);
        getEltFloat("spectrum", "amplitude")->setValue(p.amplitudePx * r.pixelScaleArcsecPerPx, false);
        getProperty("spectrum")->push(true);
    }
    for (const auto &p : r.spectrumCorrected)
    {
        getEltString("spectrum", "series")->setValue("corrected", false);
        getEltFloat("spectrum", "period")->setValue(p.periodS, false);
        getEltFloat("spectrum", "amplitude")->setValue(p.amplitudePx * r.pixelScaleArcsecPerPx, false);
        getProperty("spectrum")->push(true);
    }
    getProperty("spectrum")->emitAll();

    // Common-problem advice from the OST session log (richer internal state
    // than the PHD2-format log carries - see libs/ostguidelogadvisor.h).
    // Nothing to do if the session log wasn't enabled for this run.
    if (mSessionLog.fileName().isEmpty())
    {
        logInfo("Guide log analysis: enable the OST session log (sessionlog/enable) for backlash/windup/calibration advice");
    }
    else
    {
        const QStringList advice = OSTGuideLogAdvisor::Advise(mSessionLog.fileName());
        if (advice.isEmpty())
            logInfo("Guide log analysis: no common guiding problem flagged by the OST session log");
        else
            for (const QString &line : advice)
                logWarning("Guide log analysis: %1", {line});
    }
}

void Guider::SMRequestFrameReset()
{
    //logInfo("SMRequestFrameReset");
    if (!frameReset(getString("devices", "guidecamera")))
    {
        setStateEvent(OST::Error, "error", "devicefailed", "camera failed");
        emit Abort();
        return;
    }
    armWatchdog();   // waiting for CCD_FRAME_RESET -> IPS_OK
    emit RequestFrameResetDone();
}


void Guider::SMRequestExposure()
{
    //logInfo("SMRequestExposure");
    if (!requestCapture(getString("devices", "guidecamera"), getFloat("parms", "exposure"), getInt("parms", "gain"), getInt("parms",
                        "offset")))
    {
        setStateEvent(OST::Error, "error", "devicefailed", "camera failed");
        emit Abort();
        return;
    }
    mExpectingFrame = true;
    armWatchdog();   // waiting for the exposure BLOB
    emit RequestExposureDone();
}
startracker::Params Guider::trackParams()
{
    startracker::Params p;   // startracker's own defaults if a param is missing
    if (getEltInt("guidemisc", "matchmaxstars"))   p.maxStars   = getInt("guidemisc", "matchmaxstars");
    if (getEltInt("guidemisc", "matchmininliers")) p.minInliers = getInt("guidemisc", "matchmininliers");
    if (getEltInt("guidemisc", "matchgate"))       p.coarseGate = getInt("guidemisc", "matchgate");
    p.fineGate = qBound(0.4, p.coarseGate * 0.3, 2.0);
    return p;
}

void Guider::SMComputeFirst()
{
    // Snapshot the current star field as the fixed reference. The star-tracker
    // works directly on star positions, no pre-indexing needed.
    mStarsFirst = _solver.stars;

    emit ComputeFirstDone();
}
void Guider::SMComputeCal()
{
    //qDebug()  << "SMComputeCal" << mCalStep << mCalState;
    const QVector<startracker::Star> cur = toTrackStars(_solver.stars);
    const startracker::Params tp = trackParams();

    // Per-pulse increment: current vs previous calibration frame (drives the
    // pulse-rate calculation).
    startracker::MatchResult inc = startracker::match(toTrackStars(mPrevStars), cur,
                                   mDxPrev, mDyPrev, tp);
    // Total drift vs the initialization reference (display only).
    startracker::MatchResult tot = startracker::match(toTrackStars(mStarsFirst), cur,
                                   0.0, 0.0, tp);

    if (!inc.ok)
    {
        logError("Calibration: lost star correlation (ref=%1 cur=%2 matched=%3, need %4) - abort",
        {
            QString::number(inc.nRef), QString::number(inc.nCur),
            QString::number(inc.nInliers), QString::number(tp.minInliers)
        });
        setStateEvent(OST::Error, "error", "nostars", "no correlation");
        emit Abort();
        return;
    }
    logInfo("Calibration match: d=(%1,%2)px  matched %3/%4  rms=%5px",
    {
        QString::number(inc.dx, 'f', 2), QString::number(inc.dy, 'f', 2),
        QString::number(inc.nInliers), QString::number(inc.nCur),
        QString::number(inc.rms, 'f', 2)
    });
    mDxPrev = inc.dx;
    mDyPrev = inc.dy;
    if (tot.ok)
    {
        mDxFirst = tot.dx;
        mDyFirst = tot.dy;

        // Safety: the passes only pulse in one direction, so with a large pulse
        // or a bad mount the star can walk off the sensor. Abort while it is
        // still trackable rather than losing it mid-pass.
        double excursion = sqrt(square(mDxFirst) + square(mDyFirst));
        double maxExc = getFloat("calParams", "calmaxexcursion")
                        * qMin<double>(mAnalysisImage->getStats().width, mAnalysisImage->getStats().height);
        if (maxExc > 0 && excursion > maxExc)
        {
            logError("Calibration: star has drifted %1 px from start (limit %2) - Abort. Reduce the calibration pulse or check tracking.",
            {QString::number(excursion, 'f', 0), QString::number(maxExc, 'f', 0)});
            setStateEvent(OST::Error, "error", "caloffframe", "star drifted too far");
            emit Abort();
            return;
        }
    }

    // The DEC backlash kick's own resulting movement isn't a clean measurement
    // (that's the point - it's meant to be absorbed by mechanical backlash),
    // so it's excluded from the rate calculation below.
    if (!mCalAwaitingKick)
    {
        mDxvector.push_back(mDxPrev);
        mDyvector.push_back(mDyPrev);
    }

    mPrevStars = _solver.stars;

    bool wasKick = mCalAwaitingKick;
    mCalAwaitingKick = false;

    if (mSessionLog.isOpen())
    {
        QString dirLabel = wasKick
                            ? QString(mCalState == 2 ? "kick-before-North" : "kick-before-South")
                            : QString(mCalState == 0 ? "West" : mCalState == 1 ? "East" : mCalState == 2 ? "North" : "South");
        int pulseMs = (mPulseN > 0) ? mPulseN : (mPulseS > 0) ? mPulseS : (mPulseE > 0) ? mPulseE : mPulseW;
        QJsonObject f;
        f["state"] = mCalState;
        f["step"] = mCalStep;
        f["direction"] = dirLabel;
        f["pulseMs"] = pulseMs;
        f["dx"] = inc.dx;
        f["dy"] = inc.dy;
        f["rms"] = inc.rms;
        f["isKick"] = wasKick;
        f["retry"] = mCalRetry;
        mSessionLog.write("cal_pulse", f);
    }

    mPulseN = 0;
    mPulseS = 0;
    mPulseE = 0;
    mPulseW = 0;

    if (!wasKick)
    {
        mCalStep++;

        // Send progress messages during calibration
        QString directionName;
        if (mCalState == 0) directionName = "West";
        else if (mCalState == 1) directionName = "East";
        else if (mCalState == 2) directionName = "North";
        else if (mCalState == 3) directionName = "South";

        logInfo("Calibration %1 - step %2/%3", {directionName, QString::number(mCalStep), QString::number(getInt("calParams", "calsteps"))});

        if (mCalStep >= getInt("calParams", "calsteps") )
        {
            double ddx = 0;
            double ddy = 0;
            for (unsigned int i = 0; i < mDxvector.size(); i++)
            {
                ddx = ddx + mDxvector[i];
                ddy = ddy + mDyvector[i];
            }
            ddx = ddx / (mDxvector.size());
            ddy = ddy / (mDyvector.size());

            // Keep each pass' mean (ref-cur) increment; the axis rates and the CCD
            // orientation are derived below from the antisymmetric combinations
            // West-East and North-South, which cancel the sidereal / periodic-error
            // drift that otherwise biases every one-directional pass.
            mCalPassMean[mCalState][0] = ddx;
            mCalPassMean[mCalState][1] = ddy;

            double ech = getSampling();
            double rawMag = sqrt(square(ddx) + square(ddy));
            double rawRate = (rawMag > 1e-6) ? getInt("calParams", "pulse") / rawMag : 0;
            const char *dir = (mCalState == 0) ? "West" : (mCalState == 1) ? "East"
                              : (mCalState == 2) ? "North" : "South";
            const char *evk = (mCalState == 0) ? "westcomplete" : (mCalState == 1) ? "estcomplete"
                              : (mCalState == 2) ? "northcomplete" : "southcomplete";
            if (mCalState == 0)
            {
                mCalPulseW = rawRate;
                mCalMountPointingWest = mMountPointingWest;
            }
            else if (mCalState == 1) mCalPulseE = rawRate;
            else if (mCalState == 2) mCalPulseN = rawRate;
            else                     mCalPulseS = rawRate;
            logInfo("%1 pass: increment (ref-cur)=(%2,%3)px  raw %4 ms/px (drift=%5\")",
            {
                QString(dir), QString::number(ddx, 'f', 2), QString::number(ddy, 'f', 2),
                QString::number(rawRate, 'f', 1), QString::number(rawMag * ech, 'f', 2)
            });
            if (mSessionLog.isOpen())
            {
                QJsonObject f;
                f["direction"] = QString(dir);
                f["meanDx"] = ddx;
                f["meanDy"] = ddy;
                f["rawRateMsPerPx"] = rawRate;
                mSessionLog.write("cal_pass", f);
            }
            setStateEvent(OST::Busy, "cal", evk, evk);

            mCalStep = 0;
            mCalState++;
            mDxvector.clear();
            mDyvector.clear();

            if (mCalState >= 4)
            {
                // --- combine the 4 passes -------------------------------------------
                double dRAx = (mCalPassMean[0][0] - mCalPassMean[1][0]) / 2.0;
                double dRAy = (mCalPassMean[0][1] - mCalPassMean[1][1]) / 2.0;
                double dDEx = (mCalPassMean[2][0] - mCalPassMean[3][0]) / 2.0;
                double dDEy = (mCalPassMean[2][1] - mCalPassMean[3][1]) / 2.0;
                double bgx  = (mCalPassMean[0][0] + mCalPassMean[1][0]) / 2.0;  // background drift estimate
                double bgy  = (mCalPassMean[0][1] + mCalPassMean[1][1]) / 2.0;

                double magRA = sqrt(square(dRAx) + square(dRAy));
                double magDE = sqrt(square(dDEx) + square(dDEy));
                mCalPulseRA  = (magRA > 1e-6) ? getInt("calParams", "pulse") / magRA : 0;
                mCalPulseDEC = (magDE > 1e-6) ? getInt("calParams", "pulse") / magDE : 0;

                // CCD orientation from BOTH axes (Ekos-style two-estimate average).
                double angleRA = atan2(dRAy, dRAx);
                double angleDE = atan2(-dDEx, dDEy);   // DEC axis expressed in the RA-axis convention
                if (fabs(atan2(sin(angleDE - angleRA), cos(angleDE - angleRA))) > PI / 2.0)
                    angleDE += PI;                     // resolve the 180-deg ambiguity against the RA axis
                mCalCcdOrientation = atan2(sin(angleRA) + sin(angleDE), cos(angleRA) + cos(angleDE));

                // --- B2 test: is the drift -> RA/DEC transform a correct rotation? ---
                // It's coded as a reflection: [cos, sin ; sin, -cos] (det = -1),
                // meant to fold in the image Y-flip. Feed the two clean calibration
                // vectors through it: a pure-RA move must come out ~(+-|RA|, 0), a
                // pure-DEC move ~(0, +-|DEC|). Cross-leak, or an RA/DEC axis
                // separation far from +-90 deg, means theta or the image handedness
                // is wrong.
                {
                    const double c = cos(mCalCcdOrientation), s = sin(mCalCcdOrientation);
                    double raOnRA =  dRAx * c + dRAy * s,  deOnRA = dRAx * s - dRAy * c;
                    double raOnDE =  dDEx * c + dDEy * s,  deOnDE = dDEx * s - dDEy * c;
                    // physical image-plane angle between the two calibration axes
                    double dirDE = atan2(dDEy, dDEx);
                    double sep = atan2(sin(dirDE - angleRA), cos(dirDE - angleRA)) * 180.0 / PI;
                    logInfo("B2 test: rot(RAaxis)=(%1,%2) [want (+-%3,~0)]  rot(DECaxis)=(%4,%5) [want (~0,+-%6)]",
                    {
                        QString::number(raOnRA, 'f', 2), QString::number(deOnRA, 'f', 2), QString::number(magRA, 'f', 2),
                        QString::number(raOnDE, 'f', 2), QString::number(deOnDE, 'f', 2), QString::number(magDE, 'f', 2)
                    });
                    logInfo("B2 test: RA-DEC axis separation=%1 deg (want +-90)  RA-axis DEC-leak=%2%%  DEC-axis RA-leak=%3%%",
                    {
                        QString::number(sep, 'f', 1),
                        QString::number(magRA > 1e-6 ? 100.0 * fabs(deOnRA) / magRA : 0, 'f', 1),
                        QString::number(magDE > 1e-6 ? 100.0 * fabs(raOnDE) / magDE : 0, 'f', 1)
                    });
                }

                // Calibration quality: how much of each per-pulse increment was the
                // constant background drift (tracking / polar-alignment error) rather
                // than the pulse itself. High ratio -> the differenced rates rest on
                // a shaky assumption and the mount's polar alignment is likely poor.
                double bgMag = sqrt(square(bgx) + square(bgy));
                double sigMin = qMin(magRA, magDE);
                double driftRatio = (sigMin > 1e-6) ? bgMag / sigMin : 999.0;
                double maxRatio = getFloat("calParams", "calmaxdriftratio");

                logInfo("Calibration: RA %1 ms/px, DEC %2 ms/px, angle %3 deg (RA %4 / DE %5), background drift (%6,%7) px/frame, drift ratio %8",
                {
                    QString::number(mCalPulseRA, 'f', 1), QString::number(mCalPulseDEC, 'f', 1),
                    QString::number(mCalCcdOrientation * 180.0 / PI, 'f', 1),
                    QString::number(angleRA * 180.0 / PI, 'f', 1), QString::number(angleDE * 180.0 / PI, 'f', 1),
                    QString::number(bgx, 'f', 2), QString::number(bgy, 'f', 2),
                    QString::number(driftRatio, 'f', 2)
                });

                OST::State qual = (driftRatio < 0.30) ? OST::Ok
                                  : (maxRatio <= 0 || driftRatio < maxRatio) ? OST::Busy : OST::Error;
                getEltLight("calibrationvalues", "calqual")->setValue(qual, true);

                if (maxRatio > 0 && driftRatio > maxRatio)
                {
                    mCalRetry++;
                    int maxRetry = getInt("calParams", "calmaxretries");
                    logWarning("Calibration quality poor: background drift is %1x the pulse signal (limit %2) - check the mount's polar alignment",
                    {QString::number(driftRatio, 'f', 2), QString::number(maxRatio, 'f', 2)});

                    if (mSessionLog.isOpen())
                    {
                        QJsonObject f;
                        f["driftRatio"] = driftRatio;
                        f["maxRatio"] = maxRatio;
                        f["retry"] = mCalRetry;
                        f["willRetry"] = (mCalRetry <= maxRetry);
                        mSessionLog.write("cal_quality_reject", f);
                    }

                    if (mCalRetry <= maxRetry)
                    {
                        logWarning("Retrying calibration (%1/%2)", {QString::number(mCalRetry), QString::number(maxRetry)});
                        mCalState = 0;
                        mCalStep = 0;
                        mCalAwaitingKick = false;
                        mDxvector.clear();
                        mDyvector.clear();
                        for (int i = 0; i < 4; i++) mCalPassMean[i][0] = mCalPassMean[i][1] = 0;
                        mDxPrev = 0;
                        mDyPrev = 0;
                        mPulseW = getInt("calParams", "pulse");   // restart the West pass
                        setStateEvent(OST::Busy, "cal", "calretry", "calibration retry");
                        emit ComputeCalDone();                     // -> RequestCalPulses
                        return;
                    }

                    logError("Calibration failed: still poor after %1 retries - Abort. Fix the mount's polar alignment.",
                    {QString::number(maxRetry)});
                    setStateEvent(OST::Error, "error", "calbad", "calibration quality too poor");
                    emit Abort();
                    return;
                }
                mCalRetry = 0;

                mCalMountDEC = mMountDEC;
                double decCompensation = cos(mCalMountDEC * PI / 180.0);
                double calPulseRAmeas = mCalPulseRA;   // rate as measured at the calibration declination
                if (decCompensation > 0.1)  // skip near the pole (RA barely moves there)
                {
                    // Normalise the RA rate to the equator: a pulse at declination d
                    // moves the star by rate*pulse*cos(d) on the sensor, so ms/px
                    // scales as 1/cos(d). Store R_meas * cos(calDEC); SMComputeGuide
                    // divides by cos(curDEC).
                    mCalPulseRA = mCalPulseRA * decCompensation;
                    logInfo("DEC normalisation: RA rate %1 ms/px at calDEC=%2 deg -> equatorial %3 ms/px (factor %4)",
                    {
                        QString::number(calPulseRAmeas, 'f', 1), QString::number(mCalMountDEC, 'f', 1),
                        QString::number(mCalPulseRA, 'f', 1), QString::number(decCompensation, 'f', 3)
                    });
                }

                // Persist: RA/DE are the rates used for guiding; N/S/E/W kept as raw
                // per-direction diagnostics (they still carry the background drift).
                getEltFloat("calibrationvalues", "calPulseRA")->setValue(mCalPulseRA);
                getEltFloat("calibrationvalues", "calPulseDE")->setValue(mCalPulseDEC);
                getEltFloat("calibrationvalues", "calPulseN")->setValue(mCalPulseN);
                getEltFloat("calibrationvalues", "calPulseS")->setValue(mCalPulseS);
                getEltFloat("calibrationvalues", "calPulseE")->setValue(mCalPulseE);
                getEltFloat("calibrationvalues", "calPulseW")->setValue(mCalPulseW);
                getEltFloat("calibrationvalues", "ccdOrientation")->setValue(mCalCcdOrientation * 180 / PI);
                getEltFloat("calibrationvalues", "calMountDEC")->setValue(mCalMountDEC);
                getEltBool("calibrationvalues", "revRA")->setValue(getBool("revCorrections", "revRA"));
                getEltBool("calibrationvalues", "revDE")->setValue(getBool("revCorrections", "revDE"), true);
                logInfo("Calibration completed successfully");
                getProperty("actions")->setState(OST::Ok, true);
                if (mSessionLog.isOpen())
                {
                    QJsonObject f;
                    f["calPulseRA"] = mCalPulseRA;
                    f["calPulseDEC"] = mCalPulseDEC;
                    f["calPulseN"] = mCalPulseN;
                    f["calPulseS"] = mCalPulseS;
                    f["calPulseE"] = mCalPulseE;
                    f["calPulseW"] = mCalPulseW;
                    f["ccdOrientationDeg"] = mCalCcdOrientation * 180.0 / PI;
                    f["backgroundDriftX"] = bgx;
                    f["backgroundDriftY"] = bgy;
                    f["driftRatio"] = driftRatio;
                    f["calMountDEC"] = mCalMountDEC;
                    f["retries"] = mCalRetry;
                    mSessionLog.write("cal_result", f);
                }
                emit CalibrationDone();
                setStateEvent(OST::Busy, "caldone", "calcompleted", "calibration completed");
                // The post-calibration position becomes the guiding reference.
                mStarsFirst = _solver.stars;
                return;
            }

            // Entering the North or South pass: take up mechanical backlash first,
            // so the timed measurement pulses that follow aren't partially wasted
            // engaging the gears.
            if (mCalState == 2 || mCalState == 3)
            {
                int kick = getInt("calParams", "decbacklashkick");
                if (kick > 0)
                {
                    if (mCalState == 2) mPulseN = kick;
                    else                mPulseS = kick;
                    mCalAwaitingKick = true;
                    logInfo("Sending %1ms DEC backlash kick before the %2 calibration pass",
                    {QString::number(kick), mCalState == 2 ? "North" : "South"});
                }
            }
        }
    }

    if (!mCalAwaitingKick)
    {
        if (mCalState == 0)
        {
            mPulseW = getInt("calParams", "pulse");
        }
        if (mCalState == 1)
        {
            mPulseE = getInt("calParams", "pulse");
        }
        if (mCalState == 2)
        {
            mPulseN = getInt("calParams", "pulse");
        }
        if (mCalState == 3)
        {
            mPulseS = getInt("calParams", "pulse");
        }
    }
    double _driftRA = mDxFirst * cos(mCalCcdOrientation) + mDyFirst *  sin(mCalCcdOrientation);
    double _driftDE = mDxFirst * sin(mCalCcdOrientation) + mDyFirst * -cos(mCalCcdOrientation);
    double ech = getSampling();
    getEltFloat("drift", "RA")->setValue(_driftRA * ech);
    getEltFloat("drift", "DEC")->setValue(_driftDE * ech);
    getProperty("drift")->push();


    emit ComputeCalDone();
}
void Guider::SMComputeGuide()
{
    mPulseW = 0;
    mPulseE = 0;
    mPulseN = 0;
    mPulseS = 0;

    // Measure drift vs the fixed reference, seeded with the previous frame's
    // drift for stability. A transient loss of correlation just skips the frame
    // (no pulse); only a run of consecutive failures aborts.
    startracker::MatchResult m = startracker::match(toTrackStars(mStarsFirst),
                                 toTrackStars(_solver.stars),
                                 mDxFirst, mDyFirst, trackParams());
    if (!m.ok)
    {
        mConsecutiveMatchFail++;
        int maxFail = getInt("guidemisc", "maxmatchfail");
        logWarning("No star correlation with reference (%1/%2) - skipping frame [ref=%3 cur=%4 matched=%5]",
        {
            QString::number(mConsecutiveMatchFail), QString::number(maxFail),
            QString::number(m.nRef), QString::number(m.nCur), QString::number(m.nInliers)
        });
        if (mConsecutiveMatchFail >= maxFail)
        {
            logError("Lost star correlation for %1 consecutive frames - Abort", {QString::number(mConsecutiveMatchFail)});
            setStateEvent(OST::Error, "error", "nostars", "no correlation");
            emit Abort();
            return;
        }
        emit ComputeGuideDone();   // pulses are all 0 -> this frame sends nothing
        return;
    }
    mConsecutiveMatchFail = 0;
    mDxFirst = m.dx;
    mDyFirst = m.dy;

    // First frame of the session: the star may not sit exactly on the fresh
    // reference (a few px of setup / slew settle). Measure it, don't correct.
    if (mFirstGuideFrame)
    {
        mFirstGuideFrame = false;
        logInfo("First guide frame: settling, no correction (drift = (%1,%2) px)",
        {QString::number(mDxFirst, 'f', 2), QString::number(mDyFirst, 'f', 2)});
        emit ComputeGuideDone();   // pulses all 0
        return;
    }

    // Dither requested: compute random displacement pulses then rebuild reference
    if (mDoDither)
    {
        double decDiv = qMax(cos(mMountDEC * PI / 180.0), 0.05);
        int ditherpixel = getInt("guidemisc", "ditherpixel");
        double randRA  = (QRandomGenerator::global()->generateDouble() * 2.0 - 1.0) * ditherpixel;
        double randDEC = (QRandomGenerator::global()->generateDouble() * 2.0 - 1.0) * ditherpixel;

        // RA: mCalPulseRA is the equatorial rate, so ms/px at the current DEC is
        // mCalPulseRA / cos(curDEC).
        if (randRA > 0)
            mPulseW = randRA * mCalPulseRA / decDiv;
        else
            mPulseE = -randRA * mCalPulseRA / decDiv;

        // DEC: calPulseDEC is raw ms/pixel, no compensation needed
        if (randDEC > 0)
            mPulseN = randDEC * mCalPulseDEC;
        else
            mPulseS = -randDEC * mCalPulseDEC;

        mDoDither = false;
        logInfo(QString("Dithering: RA=%1 px DEC=%2 px -> pulseN=%3 pulseS=%4 pulseE=%5 pulseW=%6 ms")
                .arg(randRA, 0, 'f', 1).arg(randDEC, 0, 'f', 1)
                .arg(mPulseN).arg(mPulseS).arg(mPulseE).arg(mPulseW));
        emit DitherNow();
        setStateEvent(OST::Busy, "dithering", "ditherrequest", "dither requested");
        return;
    }

    double _driftRA = mDxFirst * cos(mCalCcdOrientation) + mDyFirst *  sin(mCalCcdOrientation);
    double _driftDE = mDxFirst * sin(mCalCcdOrientation) + mDyFirst * -cos(mCalCcdOrientation);

    // Integral term: a proportional-only law cannot null a constant drift
    // (tracking / polar-alignment error) - it settles at error = drift / gain.
    // Accumulate the raw residual and add Ki * accumulator to the correction;
    // a true integrator drives the steady-state residual to zero. The
    // accumulator is clamped (anti-windup) and frozen for an axis whose pulse
    // saturated last frame; it is reset at guide start / after a dither.
    double intMax = getFloat("guideadvanced", "intmax");
    if (!mIntRAsat) mIntRA += _driftRA;
    if (intMax > 0) mIntRA = qBound(-intMax, mIntRA, intMax);
    double kiRA = getFloat("guideadvanced", "raintgain");
    double driftRAeff = _driftRA + kiRA * mIntRA;

    // DEC: selectable between the same PI integral as RA, and Hysteresis - a
    // low-pass filter on the raw error instead of an accumulator. A PI
    // integral keeps summing the same residual every frame while mechanical
    // DEC backlash absorbs pulses on a direction reversal (the star doesn't
    // move yet), then fires that pent-up correction all at once once the gears
    // engage, overshooting; Hysteresis has no such accumulator to wind up.
    double driftDEeff;
    if (getBool("decguidealgo", "hysteresis"))
    {
        double hyst = getFloat("decguidealgo", "factor");
        mDecHistory = hyst * mDecHistory + (1.0 - hyst) * _driftDE;
        driftDEeff = mDecHistory;
        mIntDE = 0;   // keep the PI accumulator inert so switching back to it mid-session starts clean
    }
    else
    {
        // Anti-windup: this frame measures the backlash kick sent last frame
        // (mDecBacklashLearning is still set, consumed further down) - that
        // residual isn't a clean drift measurement (same reasoning as the
        // calibration pass, see SMComputeCal), so don't let it feed the
        // integral. Without this, the integral keeps summing the same large
        // residual for as long as backlash is being taken up, then dumps it
        // all at once once the gears engage.
        if (!mIntDEsat && !mDecBacklashLearning) mIntDE += _driftDE;
        if (intMax > 0) mIntDE = qBound(-intMax, mIntDE, intMax);
        double kiDE = getFloat("guideadvanced", "deintgain");
        driftDEeff = _driftDE + kiDE * mIntDE;
    }

    // Per-frame diagnostic - kept but silenced, it floods the log.
    // logInfo("Guide: dxy(ref-cur)=(%1,%2)px  drift RA/DE=(%3,%4)px  I=(%5,%6)  matched=%7",
    // {
    //     QString::number(mDxFirst, 'f', 2), QString::number(mDyFirst, 'f', 2),
    //     QString::number(_driftRA, 'f', 2), QString::number(_driftDE, 'f', 2),
    //     QString::number(kiRA * mIntRA, 'f', 2), QString::number(kiDE * mIntDE, 'f', 2),
    //     QString::number(m.nInliers)
    // });

    // mCalPulseRA is the equatorial (DEC=0) rate; the rate needed at the current
    // declination is mCalPulseRA / cos(curDEC).
    double calPulseRACompensated = mCalPulseRA / qMax(cos(mMountDEC * PI / 180.0), 0.05);

    int  revRA = 1;
    if (getBool("revCorrections", "revRA")) revRA = -1;
    int  revDE = 1;
    if (getBool("revCorrections", "revDE")) revDE = -1;
    bool disRAO = getBool("disCorrections", "disRA+");
    bool disRAE = getBool("disCorrections", "disRA-");
    bool disDEN = getBool("disCorrections", "disDE+");
    bool disDES = getBool("disCorrections", "disDE-");

    if (revRA * driftRAeff > 0 && !disRAO)
    {
        mPulseE = getFloat("guidebasic", "raAgr") * revRA * driftRAeff * calPulseRACompensated;
        if (mPulseE > getInt("guidebasic", "pulsemax")) mPulseE = getInt("guidebasic", "pulsemax");
        if (mPulseE < getInt("guidebasic", "pulsemin")) mPulseE = 0;
    }
    else mPulseE = 0;

    if (revRA * driftRAeff < 0 && !disRAE)
    {
        mPulseW = -getFloat("guidebasic", "raAgr") * revRA * driftRAeff * calPulseRACompensated;
        if (mPulseW > getInt("guidebasic", "pulsemax")) mPulseW = getInt("guidebasic", "pulsemax");
        if (mPulseW < getInt("guidebasic", "pulsemin")) mPulseW = 0;
    }
    else mPulseW = 0;

    // DEC backlash compensation - step 1: learn from the previous reversal pulse's
    // effect (if one is pending), before deciding this cycle's pulse.
    if (mDecBacklashLearning)
    {
        double calPulse = mCalPulseDEC;
        double expectedReductionPx = (calPulse > 0) ? (mDecBacklashCorrection / calPulse) : 0;
        double actualReductionPx   = qAbs(mDecBacklashLastDriftDE) - qAbs(_driftDE);

        int amount = getInt("backlash", "amount");
        int step   = getInt("backlash", "step");
        int minAmt = getInt("backlash", "min");
        int maxAmt = getInt("backlash", "max");

        if (actualReductionPx < 0.8 * expectedReductionPx)
            amount = qMin(amount + step, maxAmt);
        else if (actualReductionPx > 1.2 * expectedReductionPx)
            amount = qMax(amount - step, minAmt);

        getEltInt("backlash", "amount")->setValue(amount, true);
        logInfo("DEC backlash compensation: expected %1px reduction, got %2px -> now %3ms",
        {
            QString::number(expectedReductionPx, 'f', 2),
            QString::number(actualReductionPx, 'f', 2),
            QString::number(amount)
        });

        mDecBacklashLearning = false;
    }

    // DEC backlash compensation - step 2: decide this cycle's pulse and, if the
    // direction reversed compared to the last pulse actually sent, add the current
    // compensation estimate on top and remember enough to learn from it next cycle.
    int decDir = 0; // -1 = South needed, +1 = North needed, 0 = none
    if (revDE * driftDEeff > 0 && !disDEN) decDir = -1;
    else if (revDE * driftDEeff < 0 && !disDES) decDir = 1;

    if (decDir == -1)
    {
        mPulseS = getFloat("guidebasic", "deAgr")  * revDE * driftDEeff * mCalPulseDEC;
        if (mPulseS > getInt("guidebasic", "pulsemax")) mPulseS = getInt("guidebasic", "pulsemax");
        if (mPulseS < getInt("guidebasic", "pulsemin")) mPulseS = 0;
    }
    else mPulseS = 0;

    if (decDir == 1)
    {
        mPulseN = -getFloat("guidebasic", "deAgr") * revDE * driftDEeff * mCalPulseDEC;
        if (mPulseN > getInt("guidebasic", "pulsemax")) mPulseN = getInt("guidebasic", "pulsemax");
        if (mPulseN < getInt("guidebasic", "pulsemin")) mPulseN = 0;
    }
    else mPulseN = 0;

    if (getBool("backlash", "enable") && decDir != 0 && mLastDecDir != 0 && decDir != mLastDecDir)
    {
        int amount = getInt("backlash", "amount");
        double correctionMs = (decDir == -1) ? mPulseS : mPulseN;

        logInfo("DEC direction reversed to %1 - adding %2ms backlash compensation (current estimate)",
        {decDir == -1 ? "South" : "North", QString::number(amount)});

        if (decDir == -1) mPulseS += amount;
        else               mPulseN += amount;

        mDecBacklashLearning    = true;
        mDecBacklashDir         = decDir;
        mDecBacklashCorrection  = correctionMs;
        mDecBacklashLastDriftDE = _driftDE;
    }

    if (decDir != 0) mLastDecDir = decDir;

    // Anti-windup: stop integrating an axis whose correction is already maxed out.
    int pmax = getInt("guidebasic", "pulsemax");
    mIntRAsat = (mPulseE >= pmax || mPulseW >= pmax);
    mIntDEsat = (mPulseN >= pmax || mPulseS >= pmax);

    mItt++;

    // Store drift history for RMS calculation
    mDRAvector.push_back(_driftRA * getSampling());
    mDDEvector.push_back(_driftDE * getSampling());

    // Limit vector size to rmsOver parameter
    int rmsOver = getInt("guidemisc", "rmsOver");
    while (mDRAvector.size() > (size_t)rmsOver)
    {
        mDRAvector.erase(mDRAvector.begin());
    }
    while (mDDEvector.size() > (size_t)rmsOver)
    {
        mDDEvector.erase(mDDEvector.begin());
    }

    // Calculate RMS
    double rmsRA = 0;
    double rmsDEC = 0;
    double rmsTotal = 0;

    if (mDRAvector.size() > 0)
    {
        for (size_t i = 0; i < mDRAvector.size(); i++)
        {
            rmsRA += square(mDRAvector[i]);
            rmsDEC += square(mDDEvector[i]);
        }
        rmsRA = sqrt(rmsRA / mDRAvector.size());
        rmsDEC = sqrt(rmsDEC / mDDEvector.size());
        rmsTotal = sqrt(square(rmsRA) + square(rmsDEC));
    }

    // A rolling RMS built from only a couple of samples is dominated by
    // whatever residual happened to land first - typically still elevated
    // right after the forced no-correction first frame (SMComputeGuide's
    // own mFirstGuideFrame block). Not yet a meaningful "is guiding
    // stable" signal, so hold it at 0 until the window has filled up a
    // bit - same spirit as excluding that first frame from correction.
    // Matters beyond cosmetics: Sequencer aborts the moment live rmsTotal
    // exceeds guideparameters.rmsthreshold even once (sequencer.cpp), so
    // an early transient here previously could abort a perfectly fine run.
    enum { MIN_RMS_SAMPLES = 5 };
    if (mDRAvector.size() < MIN_RMS_SAMPLES)
        rmsRA = rmsDEC = rmsTotal = 0;

    getProperty("drift")->setGridLimit(rmsOver);
    getProperty("guiding")->setGridLimit(rmsOver);

    getEltInt("values", "pulseN")->setValue(mPulseN);
    getEltInt("values", "pulseS")->setValue(mPulseS);
    getEltInt("values", "pulseE")->setValue(mPulseE);
    getEltInt("values", "pulseW")->setValue(mPulseW);
    getEltFloat("values", "rmsRA")->setValue(rmsRA);
    getEltFloat("values", "rmsDEC")->setValue(rmsDEC);
    getEltFloat("values", "rmsTotal")->setValue(rmsTotal, true);
    double ech = getSampling();
    getEltFloat("drift", "RA")->setValue(_driftRA * ech);
    getEltFloat("drift", "DEC")->setValue(_driftDE * ech, true);
    getProperty("drift")->push();

    double tt = QDateTime::currentDateTime().toMSecsSinceEpoch();
    getEltFloat("guiding", "time")->setValue(tt);
    getEltFloat("guiding", "RA")->setValue(_driftRA * ech);
    getEltFloat("guiding", "DE")->setValue(_driftDE * ech);
    getEltFloat("guiding", "pDE")->setValue(mPulseN - mPulseS);
    getEltFloat("guiding", "pRA")->setValue( mPulseE - mPulseW);
    getEltFloat("guiding", "SNR")->setValue(_image->getStats().SNR);
    getEltFloat("guiding", "RMS")->setValue(rmsTotal);
    getProperty("guiding")->push();

    setStateEvent(OST::Busy, "guiding", "guideRMS", "guide RMS",
                  rmsTotal);
    setStateEvent(OST::Busy, "guiding", "guideSNR", "guide SNR",
                  qRound(_image->getStats().SNR));

    writeGuideLogRow(_driftRA, _driftDE, driftRAeff, driftDEeff, revRA, revDE);

    emit ComputeGuideDone();
}
void Guider::SMRequestPulses()
{

    //logInfo("SMRequestPulses");
    INDI::BaseDevice dp = getDevice(getString("devices", "guidest4").toStdString().c_str());

    if (mPulseN > 0)
    {
        //qDebug() << "********* Pulse  N " << mPulseN;
        mPulseDECfinished = false;
        INDI::PropertyNumber prop = dp.getNumber("TELESCOPE_TIMED_GUIDE_NS");
        if (!prop.isValid())
        {
            logWarning("SMRequestPulses - %1 has no TELESCOPE_TIMED_GUIDE_NS - DEC pulse (N) never sent, mPulseDECfinished would never clear",
                       {getString("devices", "guidest4")});
            mPulseDECfinished = true;
        }
        else
        {
            for (std::size_t i = 0; i < prop.size(); i++)
            {
                if (strcmp(prop[i].name, "TIMED_GUIDE_N") == 0)
                {
                    prop[i].value = mPulseN;
                }
                else prop[i].value = 0;
            }
            sendNewNumber(prop);
        }
    }

    if (mPulseS > 0)
    {
        mPulseDECfinished = false;
        //qDebug()  << "********* Pulse  S " << mPulseS;
        INDI::PropertyNumber prop = dp.getNumber("TELESCOPE_TIMED_GUIDE_NS");
        if (!prop.isValid())
        {
            logWarning("SMRequestPulses - %1 has no TELESCOPE_TIMED_GUIDE_NS - DEC pulse (S) never sent, mPulseDECfinished would never clear",
                       {getString("devices", "guidest4")});
            mPulseDECfinished = true;
        }
        else
        {
            for (std::size_t i = 0; i < prop.size(); i++)
            {
                if (strcmp(prop[i].name, "TIMED_GUIDE_S") == 0)
                {
                    prop[i].value = mPulseS;
                }
                else prop[i].value = 0;
            }
            sendNewNumber(prop);
        }
    }

    if (mPulseE > 0)
    {
        mPulseRAfinished = false;
        //qDebug()  << "********* Pulse  E " << mPulseE;
        INDI::PropertyNumber prop = dp.getNumber("TELESCOPE_TIMED_GUIDE_WE");
        if (!prop.isValid())
        {
            logWarning("SMRequestPulses - %1 has no TELESCOPE_TIMED_GUIDE_WE - RA pulse (E) never sent, mPulseRAfinished would never clear",
                       {getString("devices", "guidest4")});
            mPulseRAfinished = true;
        }
        else
        {
            for (std::size_t i = 0; i < prop.size(); i++)
            {
                if (strcmp(prop[i].name, "TIMED_GUIDE_E") == 0)
                {
                    prop[i].value = mPulseE;
                }
                else prop[i].value = 0;
            }
            sendNewNumber(prop);
        }
    }

    if (mPulseW > 0)
    {
        mPulseRAfinished = false;
        //qDebug()  << "********* Pulse  W " << mPulseW;
        INDI::PropertyNumber prop = dp.getNumber("TELESCOPE_TIMED_GUIDE_WE");
        if (!prop.isValid())
        {
            logWarning("SMRequestPulses - %1 has no TELESCOPE_TIMED_GUIDE_WE - RA pulse (W) never sent, mPulseRAfinished would never clear",
                       {getString("devices", "guidest4")});
            mPulseRAfinished = true;
        }
        else
        {
            for (std::size_t i = 0; i < prop.size(); i++)
            {
                if (strcmp(prop[i].name, "TIMED_GUIDE_W") == 0)
                {
                    prop[i].value = mPulseW;
                }
                else prop[i].value = 0;
            }
            sendNewNumber(prop);
        }
    }

    emit RequestPulsesDone();

    if ((mPulseN == 0) && (mPulseS == 0) && (mPulseE == 0) && (mPulseW == 0))
    {
        emit PulsesDone();   // nothing to send this cycle
    }
    else
    {
        armWatchdog();       // waiting for TELESCOPE_TIMED_GUIDE_* -> IPS_IDLE
    }
}

void Guider::SMFindStars()
{

    //logInfo("SMFindStars");
    connect(this, &IndiModule::starsFound, this, &Guider::OnSucessSEP, Qt::UniqueConnection);
    _solver.stars.clear();
    armWatchdog();   // waiting for the SEP extraction to finish
    findStars([this]()
    {
        return builtInSolverProfiles()[0];
    });
}

void Guider::refreshPreview()
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    OST::ImgData dta = img->ImgStats();

    double ech = getSampling();
    dta.HFRavg = _solver.HFRavg * ech;
    dta.starsCount = _solver.stars.size();

    // Draw star circles (radius = 2 × HFR) on the image and refresh the JPEG
    QImage rawImage = img->getRawQImage();
    QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
    im.setColorTable(rawImage.colorTable());
    {
        QPainter painter(&im);
        painter.setPen(QPen(Qt::red, 2));
        for (const FITSImage::Star &star : _solver.stars)
        {
            double r = star.HFR * 3;
            painter.drawEllipse(QPointF(star.x / 2.0, star.y / 2.0), r, r);
        }
        painter.setPen(QPen(Qt::green, 2));
        for (const FITSImage::Star &star : mStarsFirst)
        {
            double r = star.HFR * 3;
            painter.drawEllipse(QPointF(star.x / 2.0, star.y / 2.0), r, r);
        }
    }
    int quality = getInt("imgparms", "jpegquality");
    atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);
    dta.mUrlJpeg = getModuleName() + ".jpeg";

    getEltImg("image", "image")->setValue(dta, true);
}

void Guider::OnSucessSEP()
{
    disconnect(this, &IndiModule::starsFound, this, &Guider::OnSucessSEP);
    refreshPreview();

    if (_solver.stars.size() < 3 )
    {
        logError("We need at least 3 stars to guide - abort");
        setStateEvent(OST::Error, "error", "nostars", "no stars found");
        emit Abort();
        return;
    }

    //logInfo("SEP finished");
    emit FindStarsDone();
}

void Guider::SMAbort()
{
    logInfo("Aborting guiding");
    closeGuideLog();
    closeSessionLog();
    disarmWatchdog();
    mExpectingFrame = false;
    getEltBool("actions", "calibrate")->setValue(false, true);
    getEltBool("actions", "abortguider")->setValue(false, true);
    getEltBool("actions", "guide")->setValue(false, true);
    getEltBool("actions", "resetcalibration")->setValue(false, true);
    getEltBool("actions", "abortguider")->setValue(true, true);
    // Whatever triggered this abort (lost star correlation, calibration
    // failure...) may have just set Error moments ago - don't stamp over
    // it, the sequencer/planner still need to see that it failed.
    bool wasError = getProperty("actions")->state() == OST::Error;
    if (!wasError)
        getProperty("actions")->setState(OST::Ok, true);


    disconnect(&mSMInit,        &QStateMachine::finished, nullptr, nullptr);
    disconnect(&mSMCalibration, &QStateMachine::finished, nullptr, nullptr);
    mSMInit.stop();
    mSMCalibration.stop();
    mSMGuide.stop();

    emit AbortDone();
    // Defer the "ready" notification so the queued Abort→End transition
    // is fully processed before the sequencer can call guide/start again.
    QTimer::singleShot(0, this, [this, wasError]()
    {
        if (!wasError)
            setStateEvent(OST::Ok, "ready", "abortguide", "Abort guide");
        logInfo("Guiding aborted");
    });

}

