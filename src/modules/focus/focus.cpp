#include "focus.h"
#include "polynomialfit.h"
#include "version.cc"
#include <cmath>
#include <algorithm>
#include <limits>
#include <utility>
#include <QPainter>
#include <gsl/gsl_vector.h>
#include <gsl/gsl_matrix.h>
#include <gsl/gsl_multifit.h>

Focus *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Focus *basemodule = new Focus(name, label, profile, availableModuleLibs);
    return basemodule;
}

Focus::Focus(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)

{
    Q_INIT_RESOURCE(focus);

    loadOstPropertiesFromFile(":focus.json");

    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Focus (scxml)");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("template", "focus");

    pMachine = QScxmlStateMachine::fromFile(":focus.scxml");
    setupMachineConnections();



    _startpos =          getEltInt("focusmechanics", "startpos")->value();
    _steps =             getEltInt("focusmechanics", "steps")->value();
    _iterations =        getEltInt("focusmechanics", "iterations")->value();
    _loopIterations =    getEltInt("focusmechanics", "loopIterations")->value();
    _backlash =          getEltInt("focusmechanics", "backlash")->value();

    defineMeAsFocuser();
    giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
    giveMeAFocuser();
    giveMeADevice("filter", "Filter wheel", INDI::BaseDevice::FILTER_INTERFACE);

    // Issue #293 - the backlash diagnostic is specific to this module's
    // own sweep orchestration (startBacklashEstimation()/SMFocusDone()),
    // not a generic focuser action, so it joins "actions" here rather
    // than inside IndiModule::defineMeAsFocuser().
    OST::PropertyMulti *actions = getProperty("actions");
    OST::ElementBool *backlashEstimation = new OST::ElementBool("backlashestimation", "Backlash estimation", "foc60",
            "");
    backlashEstimation->setValue(false, false);
    backlashEstimation->setDirectEdit(true);
    backlashEstimation->setPreIcon("compare_arrows");
    actions->addElt(backlashEstimation);

}

Focus::~Focus()
{

}
void Focus::onExternalEvent(OST::ExtEvent event)
{

    // Handle external autofocus request from other modules (e.g., sequencer)
    //if (e.type == "requestautofocus" && getModuleName() == e.module)
    //{
    //    logInfo("Autofocus requested by another module - starting");
    //    getProperty("actions")->setState(OST::Busy, true);
    //    startCoarse();
    //    return;
    //}

    // onExternalEventBase already applied the incoming SV value before this
    // runs - getBool() below reads exactly what this click just set. A key
    // match alone used to be enough to fire every one of these (setValue()'s
    // return only reflects min/max validity, never false for a plain bool),
    // so a click that toggled one of these off re-ran the same action.
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "actions")
    {
        if (event.eltkey == "autofocus" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                getEltBool("actions", "abortfocus")->setValue(false, true);
                getProperty(event.prpkey)->setState(OST::Busy, true);
                startCoarse();
            }
        }
        if (event.eltkey == "abortfocus" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                getEltBool("actions", "autofocus")->setValue(false, true);
                getEltBool("actions", "loop")->setValue(false, true);
                getEltBool("actions", "backlashestimation")->setValue(false, true);
                getProperty(event.prpkey)->setState(OST::Ok, true);
                getEltPrg("progress", "global")->setPrgValue(0, true);
                getEltPrg("progress", "global")->setDynLabel("Aborted", true);
                getProperty("parms")->enable();
                getProperty("devices")->enable();
                getProperty("focusmechanics")->enable();
                getProperty("focusanalysis")->enable();
                enableFocusControls();
                _loopRunning = false;
                _backlashEstimationRunning = false;
                pMachine->submitEvent("abort");
                pMachine->stop();
            }
        }
        if (event.eltkey == "loop" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                getEltBool("actions", "autofocus")->setValue(false, true);
                getEltBool("actions", "abortfocus")->setValue(false, true);
                getProperty(event.prpkey)->setState(OST::Busy, true);
                startLoop();
            }
        }
        if (event.eltkey == "backlashestimation" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                getEltBool("actions", "abortfocus")->setValue(false, true);
                getEltBool("actions", "loop")->setValue(false, true);
                getProperty(event.prpkey)->setState(OST::Busy, true);
                startBacklashEstimation();
            }
        }
    }

}

void Focus::updateProperty(INDI::Property p)
{
    // Chain up: IndiModule::updateProperty() refreshes devices.*'s own LOV
    // on a CONNECTION change (issue #231) - overriding this method
    // entirely, as this one does, otherwise silently skips that.
    IndiModule::updateProperty(p);

    // This callback runs on the INDI client's own socket thread - every
    // submit to pMachine below goes through postSmEvent() (issue #291:
    // submitEvent() called directly from here raced the main thread
    // draining the same queue, corrupting it).
    if (
        (QString(p.getDeviceName()) == getString("devices", "camera") )
        &&  (p.getState() == IPS_ALERT)
    )
    {
        emit cameraAlert();
        postSmEvent("cameraAlert");
    }
    if (
        (QString(p.getDeviceName()) == getString("devices", "focuser"))
        &&  (QString(p.getName())   == "ABS_FOCUS_POSITION")
    )
    {
        INDI::PropertyNumber n = p;
        getEltInt("values", "focpos")->setValue(n[0].value, true);

        if (n.getState() == IPS_OK)
        {
            postSmEvent("GotoBestDone");
            postSmEvent("BacklashBestDone");
            postSmEvent("BacklashDone");
            postSmEvent("GotoNextDone");
            postSmEvent("GotoStartDone");
            getEltFloat("results", "pos")->setValue(n[0].value, true);
        }
    }
    if (
        (QString(p.getDeviceName()) == getString("devices", "camera"))
        &&  (QString(p.getName())   == "CCD_FRAME_RESET")
        &&  (p.getState() == IPS_OK)
    )
    {
        INDI::PropertySwitch n = p;
        //sendMessage("FrameResetDone");
        postSmEvent("FrameResetDone");
    }
    if (QString(p.getName()) == "CCD1")
    {
        newBLOB(p);
    }

}

void Focus::refreshPreview()
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    QString camera = getString("devices", "camera");
    int quality = getInt("imgparms", "jpegquality");
    QImage rawImage = img->getRawQImage();

    // Sharpness ROI frame, drawn on the preview only (never on the
    // buffer the analysis itself reads) - see imagequality.h's own doc
    // comment on laplacianVarianceSharpness() for the matching rect
    // computation used there.
    double roiPercent = getFloat("focusanalysis", "sharpnessroi");
    if (getBool("focusanalysis", "usesharpness") && roiPercent < 100.0)
    {
        QImage overlay = rawImage.convertToFormat(QImage::Format_RGB32);
        overlay.setColorTable(rawImage.colorTable());
        int rw = qMax(1, int(overlay.width() * roiPercent / 100.0));
        int rh = qMax(1, int(overlay.height() * roiPercent / 100.0));
        int rx = (overlay.width() - rw) / 2;
        int ry = (overlay.height() - rh) / 2;
        QPainter painter(&overlay);
        painter.setPen(QPen(Qt::red, 3));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rx, ry, rw, rh);
        painter.end();
        rawImage = overlay;
    }

    atomicSaveJpeg(rawImage, getWebroot() + "/" + getModuleName() + camera + ".jpeg", quality);
    OST::ImgData dta = img->ImgStats();
    dta.mUrlJpeg = getModuleName() + camera + ".jpeg";
    dta.mUrlFits = getModuleName() + camera + ".FITS";
    // Issue #294 - the decode/encode/save above stays on the calling
    // (INDI client) thread, only this last write onto the shared
    // ElementImg is deferred to the main thread.
    invokeOnMainThread([this, dta]() { getEltImg("image", "image")->setValue(dta, false); });
}

void Focus::newBLOB(INDI::PropertyBlob b)
{
    // Issue #294 - pMachine->isRunning()/_loopRunning decide whether the
    // rest of this function (including loadImageFromBlob()'s heavy
    // decode, which has to stay on this thread) runs at all - reading
    // them directly from here raced the main thread's own state-machine
    // processing; #291 converted every pMachine *write* reachable from
    // this file (via postSmEvent()) but left this read open at the time.
    // Bounced through invokeOnMainThreadBlocking() so the read itself
    // happens safely on the main thread; both results are reused below
    // instead of re-reading a second time.
    auto [running, looping] = invokeOnMainThreadBlocking<std::pair<bool, bool>>(
                                   [this]() { return std::make_pair(pMachine->isRunning(), _loopRunning); });

    if ((QString(b.getDeviceName()) == getString("devices", "camera")) && (running || looping))
    {
        loadImageFromBlob(b, 64, [this]()
        {
            invokeOnMainThread([this]() { getProperty("image")->setState(OST::Ok, true); });
            refreshPreview();
        });

        if (running)
        {
            postSmEvent("ExposureDone");
            postSmEvent("ExposureBestDone");
        }
        else if (looping)
        {
            measureLoopFrame();
        }

    }
}

// Safe to call from any thread - see declaration in focus.h. Queuing the
// submit onto the main thread also closes the startCoarse() race (issue
// #291): pMachine is re-read fresh when the lambda actually runs, by
// which point any delete+recreate there has already completed, both
// happening on the same (main) thread.
void Focus::postSmEvent(const QString &name)
{
    invokeOnMainThread([this, name]()
    {
        if (pMachine->isRunning())
            pMachine->submitEvent(name);
    });
}

void Focus::SMAbort()
{
    // Final_1's onEntry fires both on a real abort/error AND on
    // ComputeResult's own normal success transition - SMFocusDone()
    // already owns the latter (directly, or by deferring to
    // onBacklashSweepDone()), so there's nothing left to do here.
    if (_normalFocusEnd)
    {
        _normalFocusEnd = false;
        return;
    }

    pMachine->stop();
    getEltBool("actions", "autofocus")->setValue(false, false);
    getEltBool("actions", "backlashestimation")->setValue(false, false);
    getEltBool("actions", "abortfocus")->setValue(false, true);
    if (_backlashEstimationRunning)
    {
        logWarning("Backlash estimation aborted (pass %1/%2)", {_backlashPass, _backlashPasses});
        _backlashEstimationRunning = false;
    }
}

void Focus::setupMachineConnections()
{
    pMachine->connectToState("RequestFrameReset",  QScxmlStateMachine::onEntry(this, &Focus::SMRequestFrameReset));
    pMachine->connectToState("RequestBacklash",    QScxmlStateMachine::onEntry(this, &Focus::SMRequestBacklash));
    pMachine->connectToState("RequestGotoStart",   QScxmlStateMachine::onEntry(this, &Focus::SMRequestGotoStart));
    pMachine->connectToState("RequestExposure",    QScxmlStateMachine::onEntry(this, &Focus::SMRequestExposure));
    pMachine->connectToState("FindStars",          QScxmlStateMachine::onEntry(this, &Focus::SMFindStars));
    pMachine->connectToState("Compute",            QScxmlStateMachine::onEntry(this, &Focus::SMCompute));
    pMachine->connectToState("RequestGotoNext",    QScxmlStateMachine::onEntry(this, &Focus::SMRequestGotoNext));
    pMachine->connectToState("RequestBacklashBest", QScxmlStateMachine::onEntry(this, &Focus::SMRequestBacklashBest));
    pMachine->connectToState("RequestGotoBest",    QScxmlStateMachine::onEntry(this, &Focus::SMRequestGotoBest));
    pMachine->connectToState("RequestExposureBest", QScxmlStateMachine::onEntry(this, &Focus::SMRequestExposureBest));
    pMachine->connectToState("ComputeResult",      QScxmlStateMachine::onEntry(this, &Focus::SMComputeResult));
    pMachine->connectToState("ComputeResult",      QScxmlStateMachine::onExit(this, &Focus::SMFocusDone));
    pMachine->connectToState("ComputeLoopFrame",   QScxmlStateMachine::onEntry(this, &Focus::SMComputeLoopFrame));
    pMachine->connectToState("InitLoopFrame",      QScxmlStateMachine::onEntry(this, &Focus::SMInitLoopFrame));
    pMachine->connectToState("FindStarsFinal",     QScxmlStateMachine::onEntry(this, &Focus::SMFindStars));
    pMachine->connectToState("Final_1",            QScxmlStateMachine::onEntry(this, &Focus::SMAbort));
}

void Focus::startCoarse(bool backlashDownPhase)
{
    logInfo("Start focus");
    // Backlash estimation (issue #293) drives this same sweep through
    // startBacklashEstimation()/onBacklashSweepDone() - "backlashestimation"
    // is already the busy action in that case, "autofocus" must stay off.
    if (!_backlashEstimationRunning)
    {
        getEltBool("actions", "autofocus")->setValue(true, false);
    }
    getEltBool("actions", "abortfocus")->setValue(false, true);
    getProperty("values")->clearGrid();
    getProperty("parms")->disable();
    getProperty("devices")->disable();
    getProperty("focusmechanics")->disable();
    getProperty("focusanalysis")->disable();
    // Issue #284 - a manual click on the focuser controls panel while
    // this routine is in flight would fight its own focuser moves.
    // startLoop() deliberately does NOT do this - manually nudging the
    // focuser while a loop runs is the whole point of that mode.
    disableFocusControls();
    if (!isServerConnected()) connectIndi();
    connectDevice(getString("devices", "camera"));
    connectDevice(getString("devices", "focuser"));
    connectDevice(getString("devices", "filter"));
    setBLOBMode(B_ALSO, getString("devices", "camera").toStdString().c_str(), nullptr);
    if (getString("devices", "camera") == "CCD Simulator")
    {
        //sendModNewNumber(getString("devices", "camera"), "SIMULATOR_SETTINGS", "SIM_TIME_FACTOR", 0.01 );
    }
    enableDirectBlobAccess(getString("devices", "camera").toStdString().c_str(), nullptr);

    _posvector.clear();
    _hfdvector.clear();
    _coefficients.clear();

    _zonePosvector.clear();
    _zoneHfdvector.clear();
    _zoneCoefficients.clear();


    _iteration = 0;
    _besthfr = 99;
    _bestposfit = 0;
    _khi = 0;
    _r2 = 0;
    _zoneBestposfit.clear();

    mZoning =  getInt("focusanalysis", "zoning");
    getProperty("zones")->clearGrid();


    for (int i = 0; i < mZoning * mZoning; i++)
    {
        _zoneBestposfit.append(0);
    }

    _steps =             getEltInt("focusmechanics", "steps")->value();
    _iterations =        getEltInt("focusmechanics", "iterations")->value();
    if (backlashDownPhase)
    {
        // Issue #293 - cover the exact same absolute range as the up
        // sweep of this pass (_backlashBaseStartPos, set below when
        // backlashDownPhase is false), traversed from the opposite end.
        _sweepDirection = -1;
        _startpos = _backlashBaseStartPos + (_iterations - 1) * _steps;
    }
    else
    {
        _sweepDirection = 1;
        if (getBool("focusmechanics", "aroundinitial"))
        {
            double p = 0;
            if (!getModNumber(getString("devices", "focuser"), "ABS_FOCUS_POSITION", "FOCUS_ABSOLUTE_POSITION", p))
            {
                // Issue #288 - this return used to leave parms/devices/
                // parameters/focus-controls disabled forever (disabled near
                // the top of this function, re-enabled only by SMFocusDone()/
                // the abortfocus handler, neither of which runs from here) and
                // "autofocus" stuck at true, blocking any further attempt
                // (onExternalEvent()'s own false->true guard). submitEvent("abort")
                // was dropped too - pMachine at this point is still whatever
                // the previous run left behind (or the constructor's, on the
                // very first run), never started, so the event just sat in its
                // queue unprocessed.
                getEltBool("actions", "autofocus")->setValue(false, true);
                getEltBool("actions", "backlashestimation")->setValue(false, true);
                getProperty("parms")->enable();
                getProperty("devices")->enable();
                getProperty("focusmechanics")->enable();
                getProperty("focusanalysis")->enable();
                enableFocusControls();
                _backlashEstimationRunning = false;
                setStateEvent(OST::Error, "error", "nofocuserpos", "unable to read focuser position");
                return;
            }
            _startpos = p -  _steps * _iterations / 2;
        }
        else
        {
            _startpos =          getEltInt("focusmechanics", "startpos")->value();
        }
        _backlashBaseStartPos = _startpos;
    }
    _loopIterations =    getEltInt("focusmechanics", "loopIterations")->value();
    _backlash =          getEltInt("focusmechanics", "backlash")->value();


    setStateEvent(OST::Busy, "focusing", "startfocus", "start focusing");
    delete pMachine;
    pMachine = QScxmlStateMachine::fromFile(":focus.scxml");
    setupMachineConnections();
    pMachine->init();
    pMachine->start();
    getEltPrg("progress", "global")->setPrgValue(0, true);
    getEltPrg("progress", "global")->setDynLabel("0/" + QString::number(_iterations), true);
}

// "Backlash estimation" action (issue #293): kicks off the up sweep of
// pass 1 - the rest of the diagnostic is chained from SMFocusDone()/
// onBacklashSweepDone() below, each sweep being a plain startCoarse() run.
void Focus::startBacklashEstimation()
{
    _backlashPasses = getEltInt("focusmechanics", "backlashpasses")->value();
    if (_backlashPasses < 1)
        _backlashPasses = 1;
    _backlashEstimationRunning = true;
    _backlashPass = 1;
    _backlashDownPhase = false;
    _backlashGaps.clear();
    logInfo("Backlash estimation - pass %1/%2, up sweep", {_backlashPass, _backlashPasses});
    startCoarse(false);
}

// Continuous measure-only loop: no focuser move of its own (the point is to
// watch the metric react live while the user turns the focuser by hand),
// runs until "abortfocus". Reuses the same "values" chart as the autofocus
// V-curve, plotted against an incrementing frame index (_loopIndex) instead
// of a real focuser position - the chart has no other way to tell them
// apart, so clearing the grid at start keeps the two readouts from mixing.
void Focus::startLoop()
{
    logInfo("Start focus loop");
    getProperty("values")->clearGrid();
    // The frontend draws its polynomial-fit trend curve off "the last row
    // carrying a nonzero fitk2" (templates/focus.js's own focusCurveData()) -
    // clearGrid() wipes the ROWS, but a stale nonzero fitk2 from a previous
    // autofocus run stays on the element itself and would otherwise leak
    // into every row this loop pushes, drawing a meaningless curve across
    // the loop's fake frame-index range.
    getEltFloat("values", "fitk0")->setValue(0, false);
    getEltFloat("values", "fitk1")->setValue(0, false);
    getEltFloat("values", "fitk2")->setValue(0, true);
    getProperty("parms")->disable();
    getProperty("devices")->disable();
    getProperty("focusmechanics")->disable();
    getProperty("focusanalysis")->disable();
    if (!isServerConnected()) connectIndi();
    connectDevice(getString("devices", "camera"));
    setBLOBMode(B_ALSO, getString("devices", "camera").toStdString().c_str(), nullptr);
    enableDirectBlobAccess(getString("devices", "camera").toStdString().c_str(), nullptr);

    _loopIndex = 0;
    _loopRunning = true;
    setStateEvent(OST::Busy, "focusing", "startloop", "continuous focus measurement loop started");
    requestLoopExposure();
}

void Focus::requestLoopExposure()
{
    if (!requestCapture(getString("devices", "camera"), getFloat("parms", "exposure"), getInt("parms", "gain"),
                        getInt("parms", "offset")))
    {
        _loopRunning = false;
        getEltBool("actions", "loop")->setValue(false, true);
        getProperty("actions")->setState(OST::Error, true);
    }
}

// Same StellarSolver-or-sharpness branch as SMFindStars(), but outside the
// SCXML machine entirely - see newBLOB()'s own _loopRunning branch.
void Focus::measureLoopFrame()
{
    mAnalysisImage = currentImage();
    if (!mAnalysisImage)
        return;

    if (getBool("focusanalysis", "usesharpness"))
    {
        FITSImage::Statistic s = mAnalysisImage->getStats();
        double variance = OST::laplacianVarianceSharpness(mAnalysisImage->getImageBuffer(), s.width, s.height,
                           s.bytesPerPixel, s.min[0], s.max[0], getFloat("focusanalysis", "sharpnessroi"));
        onLoopFrameMeasured((variance > 0) ? (100.0 / variance) : 99);
        return;
    }

    // Focus has two distinct findStars() call sites (this one and
    // SMFindStars() below) with their own result handler - connect/
    // disconnect per call to IndiModule's generic starsFound(), same
    // spirit as the old per-call connect to _solver's own successSEP.
    connect(this, &IndiModule::starsFound, this, &Focus::OnLoopSucessSEP, Qt::UniqueConnection);
    findStars([this]()
    {
        return buildStarDetectionParameters();
    }, getInt("focusanalysis", "zoning"));
}

void Focus::OnLoopSucessSEP()
{
    disconnect(this, &IndiModule::starsFound, this, &Focus::OnLoopSucessSEP);
    if (!_loopRunning)
        return;

    // A single starless frame shouldn't kill an otherwise-running monitoring
    // loop (unlike the autofocus sweep's own harder "abort" on this) - skip
    // plotting it and keep going.
    if (_solver.stars.size() < 1)
    {
        logWarning("Focus loop - no stars found this frame, skipping");
        requestLoopExposure();
        return;
    }
    onLoopFrameMeasured(_solver.HFRavg * getSampling());
}

void Focus::onLoopFrameMeasured(double quality)
{
    if (!_loopRunning)
        return;

    _loopIndex++;
    getEltInt("values", "focpos")->setValue(_loopIndex, false);
    getEltFloat("values", "loopHFRavg")->setValue(quality, true);
    // Each loop frame is its own single exposure - no "Average over"
    // concept here, unlike the autofocus sweep's own per-position
    // averaging (SMCompute()'s own comment) - so this frame's real
    // intra-image star HFR deviation is a correctly-scoped error bar for
    // it (0 in sharpness mode, which has no per-star statistic at all).
    // Previously hardcoded to 0 here, which left every row showing
    // whatever a previous autofocus run (or earlier loop session) last
    // left on the element instead - same stale-error-bar symptom.
    bool const sharp = getBool("focusanalysis", "usesharpness");
    getEltFloat("values", "imgHFRdev")->setValue(sharp ? 0 : _solver.HFRavgDev * getSampling(), false);
    getStore()["values"]->push();

    OST::ImgData dta = getEltImg("image", "image")->value();
    dta.HFRavg = quality;
    getEltImg("image", "image")->setValue(dta, true);
    getEltFloat("results", "hfr")->setValue(quality, true);

    requestLoopExposure();
}

void Focus::SMRequestFrameReset()
{
    //sendMessage("SMRequestFrameReset");

    if (!frameReset(getString("devices", "camera")))
    {
        usleep(1000);
        pMachine->submitEvent("FrameResetDone");
        return;
    }

}

void Focus::SMRequestBacklash()
{
    int pos = _startpos - _sweepDirection * _backlash;
    logInfo("Moving to start position - backlash %1", {pos});
    if (!sendModNewNumber(getString("devices", "focuser"), "ABS_FOCUS_POSITION", "FOCUS_ABSOLUTE_POSITION",
                          pos))
    {
        pMachine->submitEvent("abort");
        return;
    }
    pMachine->submitEvent("RequestBacklashDone");

}

void Focus::SMRequestGotoStart()
{
    logInfo("Moving to start position %1", {_startpos});
    if (!sendModNewNumber(getString("devices", "focuser"), "ABS_FOCUS_POSITION", "FOCUS_ABSOLUTE_POSITION", _startpos))
    {
        pMachine->submitEvent("abort");
        return;
    }
    pMachine->submitEvent("RequestGotoStartDone");

}

void Focus::SMRequestExposure()
{
    logInfo("Exposure %1", {getFloat("parms", "exposure")});
    if (!requestCapture(getString("devices", "camera"), getFloat("parms", "exposure"), getInt("parms", "gain"), getInt("parms",
                        "offset")))
    {
        emit abort();
        return;
    }
    pMachine->submitEvent("RequestExposureDone");

}

// Built from "1-Default" (StellarSolver's own built-in profile list,
// stellarSolverProfiles[0] -- "Generic and not optimized for any specific
// purpose", used as-is until now), with the detection/deblending knobs
// below tuned instead of left at their native defaults -- Gilles,
// 2026-10-04, testing on a real raw sub: "le module en compte quelques
// centaines, j'ai aussi enormement de faux positifs / et en defocalise
// c'est pire, les etoiles s'etalent et sont mal detectees (pire comptent
// pour plusieurs)". A sweep across the V-curve runs from near-focus (small
// point sources) out to deliberately defocused frames at its extremes
// (large, uneven blobs/donuts), so this has to hold up across that whole
// range, not just at best focus.
//
// Two distinct native defaults are responsible:
//  - threshold_bg_multiple=2.0 (detection threshold, in multiples of the
//    background noise) is quite permissive -- plenty of pure noise peaks
//    on a real sensor clear a 2-sigma bar, read as "stars" (-> "enormement
//    de faux positifs").
//  - deblend_contrast=0.005 (0.5% of a detection's own flux) is the
//    classic over-segmentation trap: a defocused/donut-shaped star's
//    intensity profile isn't a single clean peak (ring texture, secondary
//    shadow), so SEP's deblending very easily slices it into several
//    separate "stars" (-> "les etoiles s'etalent ... comptent pour
//    plusieurs").
// minarea/r_min are raised too, as a cheaper first filter against small
// noise specks and any leftover over-segmented fragments, same spirit as
// inspector.cpp's own minArea/minRadius bounds on its separate OpenCV
// donut pipeline.
//
// All four are tunable elements on "focusanalysis" (focus.json) rather than
// hardcoded, same reasoning as inspector.cpp's own new "parms" tunables:
// the right values depend on the actual camera/gain/optics and can only
// really be found by testing against real frames, not guessed from here.
Parameters Focus::buildStarDetectionParameters()
{
    Parameters params = StellarSolver::getBuiltInProfiles()[0];
    params.listName = "Focus (tuned)";
    params.threshold_bg_multiple = getFloat("focusanalysis", "detthreshold");
    params.minarea               = getInt("focusanalysis", "detminarea");
    params.deblend_contrast      = getFloat("focusanalysis", "deblendcontrast") / 100.0;
    params.r_min                 = getFloat("focusanalysis", "detminradius");
    return params;
}

void Focus::SMFindStars()
{
    mAnalysisImage = currentImage();
    if (!mAnalysisImage)
    {
        pMachine->submitEvent("abort");
        return;
    }

    // Star-independent alternative (Moon/planets, or just no visible stars
    // in frame): skip StellarSolver entirely, score the frame with the
    // Laplacian-variance metric instead - synchronous, so FindStarsDone can
    // be submitted right away instead of waiting on starsFound().
    if (getBool("focusanalysis", "usesharpness"))
    {
        FITSImage::Statistic s = mAnalysisImage->getStats();
        double variance = OST::laplacianVarianceSharpness(mAnalysisImage->getImageBuffer(), s.width, s.height,
                           s.bytesPerPixel, s.min[0], s.max[0], getFloat("focusanalysis", "sharpnessroi"));
        _sharpnessQuality = (variance > 0) ? (100.0 / variance) : 99;
        logInfo("Sharpness variance: %1 (quality score %2)", {variance, _sharpnessQuality});
        pMachine->submitEvent("FindStarsDone");
        return;
    }

    connect(this, &IndiModule::starsFound, this, &Focus::OnSucessSEP, Qt::UniqueConnection);
    findStars([this]()
    {
        return buildStarDetectionParameters();
    }, getInt("focusanalysis", "zoning"));
}

void Focus::OnSucessSEP()
{
    disconnect(this, &IndiModule::starsFound, this, &Focus::OnSucessSEP);
    OST::ImgData dta = getEltImg("image", "image")->value();
    double ech = getSampling();
    dta.HFRavg = _solver.HFRavg * ech;
    dta.starsCount = _solver.stars.size();
    getEltImg("image", "image")->setValue(dta, true);
    getEltFloat("results", "hfr")->setValue(dta.HFRavg, true);

    if (_solver.stars.size() < 1 )
    {
        logError("We need at least 1 stars to  focus - abort");
        pMachine->submitEvent("abort");
        setStateEvent(OST::Error, "error", "nostars", "no stars");

        return;
    }
    logInfo("%1 stars found - HFR: %2", {dta.starsCount, dta.HFRavg });

    pMachine->submitEvent("FindStarsDone");
}

void Focus::SMCompute()
{
    //sendMessage("SMCompute");

    _posvector.push_back(_startpos + _sweepDirection * _iteration * _steps);
    _hfdvector.push_back(_loopHFRavg);

    for (int i = 0; i < mZoning * mZoning; i++)
    {
        if (_zoneloopHFRavg[i] != 99)
        {
            _zonePosvector[i].push_back(_startpos + _sweepDirection * _iteration * _steps);
            _zoneHfdvector[i].push_back(_zoneloopHFRavg[i]);
        }
    }

    double coeff[3], khi = 0;
    if (_posvector.size() > 2)
    {
        polynomialfit(_posvector.size(), 3, _posvector.data(), _hfdvector.data(), coeff, &khi);
        _bestposfit = -coeff[1] / (2 * coeff[2]);
        _khi = khi;

        int n = _posvector.size();
        double meanHFR = 0;
        for (double v : _hfdvector) meanHFR += v;
        meanHFR /= n;
        double tss = 0;
        for (double v : _hfdvector) tss += (v - meanHFR) * (v - meanHFR);
        _r2 = (tss > 0) ? (1.0 - khi / tss) : 1.0;
    }

    for (int i = 0; i < mZoning * mZoning; i++)
    {
        if (_zoneHfdvector[i].size() > 2)
        {
            double coeff[3], zkhi;
            polynomialfit(_posvector.size(), 3, _posvector.data(), _zoneHfdvector[i].data(), coeff, &zkhi);
            _zoneBestposfit[i] = -coeff[1] / (2 * coeff[2]);
        }
    }

    if ( _loopHFRavg < _besthfr )
    {
        _besthfr = _loopHFRavg;
        _bestpos = _startpos + _iteration * _steps;
    }

    // Real inter-exposure standard deviation across this position's own
    // "Average over" sub-exposures (_loopSamples, filled by
    // SMComputeLoopFrame()) - population stddev (divide by N, not N-1),
    // which stays well-defined (0) even at N=1.
    double loopDev = 0;
    if (!_loopSamples.empty())
    {
        double var = 0;
        for (double v : _loopSamples) var += (v - _loopHFRavg) * (v - _loopHFRavg);
        var /= _loopSamples.size();
        loopDev = std::sqrt(var);
    }
    getEltFloat("values", "imgHFRdev")->setValue(loopDev, false);

    getEltFloat("values", "loopHFRavg")->setValue(_loopHFRavg, false);
    getEltInt("values", "bestpos")->setValue(_bestpos, false);
    getEltFloat("values", "bestposfit")->setValue(_bestposfit, false);
    getEltInt("values", "focpos")->setValue(_startpos + _sweepDirection * _iteration * _steps, false);
    getEltInt("values", "iteration")->setValue(_iteration, false);
    getEltFloat("values", "khi")->setValue(khi, false);
    getEltFloat("values", "r2")->setValue(_r2, false);
    getEltFloat("values", "fitk0")->setValue(coeff[0], false);
    getEltFloat("values", "fitk1")->setValue(coeff[1], false);
    getEltFloat("values", "fitk2")->setValue(coeff[2], true);

    getStore()["values"]->push();
    getEltPrg("progress", "global")->setPrgValue(100 * _iteration / _iterations, false);
    getEltPrg("progress", "global")->setDynLabel(QString::number(_iteration + 1) + "/" + QString::number(_iterations), true);

    if (_iteration + 1 < _iterations )
    {
        _iteration++;
        pMachine->submitEvent("NextLoop");
    }
    else
    {
        pMachine->submitEvent("LoopFinished");
    }
}

void Focus::SMRequestGotoNext()
{
    int pos = _startpos + _sweepDirection * _iteration * _steps;
    logInfo("Moving to position  1 %1", {pos});
    if (!sendModNewNumber(getString("devices", "focuser"), "ABS_FOCUS_POSITION", "FOCUS_ABSOLUTE_POSITION", pos))
    {
        pMachine->submitEvent("abort");
        return;
    }
    pMachine->submitEvent("RequestGotoNextDone");
}

void Focus::SMRequestBacklashBest()
{
    int pos = _bestpos - _sweepDirection * _backlash;
    logInfo("Moving to position 2 %1", {pos});
    if (!sendModNewNumber(getString("devices", "focuser"), "ABS_FOCUS_POSITION", "FOCUS_ABSOLUTE_POSITION",
                          pos))
    {
        pMachine->submitEvent("abort");
        return;
    }
    pMachine->submitEvent("RequestBacklashBestDone");
}

void Focus::SMRequestGotoBest()
{
    int n = _posvector.size();

    // Validate polynomial fit quality before using _bestposfit
    bool fitValid = (n > 2);

    if (fitValid)
    {
        // Reject if R² is too low (poor parabolic fit)
        const double r2Threshold = 0.95;
        if (_r2 < r2Threshold)
        {
            logWarning("Polynomial fit unreliable (R²=%1 < %2) - using measured minimum", {_r2, r2Threshold});
            fitValid = false;
        }

        // Reject if vertex is outside the measured range (extrapolation is unreliable)
        double rangeMin = std::min(_startpos + 0.0, _startpos + _sweepDirection * (n - 1.0) * _steps);
        double rangeMax = std::max(_startpos + 0.0, _startpos + _sweepDirection * (n - 1.0) * _steps);
        if (_bestposfit < rangeMin || _bestposfit > rangeMax)
        {
            logWarning("Fit vertex %1 outside measured range [%2, %3] - using measured minimum", {_bestposfit, rangeMin, rangeMax});
            fitValid = false;
        }
        logInfo("Polynomial fit reliability (bad / 0.95 / good / 0.99 / excellent)  : R²=%1", {_r2});
    }

    if (!fitValid)
    {
        logWarning("Falling back to measured minimum position %1", {_bestpos});
        _bestposfit = _bestpos;
    }

    logInfo("Moving to best position %1", {(int)_bestposfit});
    if (!sendModNewNumber(getString("devices", "focuser"), "ABS_FOCUS_POSITION", "FOCUS_ABSOLUTE_POSITION", int(_bestposfit)))
    {
        pMachine->submitEvent("abort");
        return;
    }
    pMachine->submitEvent("RequestGotoBestDone");
}

void Focus::SMRequestExposureBest()
{
    logInfo("Exposure %1", {getFloat("parms", "exposure")});
    if (!sendModNewNumber(getString("devices", "camera"), "CCD_EXPOSURE", "CCD_EXPOSURE_VALUE", getEltFloat("parms",
                          "exposure")->value()))
    {
        pMachine->submitEvent("abort");
        return;
    }
    double mFinalPos = 0;
    if (!getModNumber(getString("devices", "focuser"), "ABS_FOCUS_POSITION", "FOCUS_ABSOLUTE_POSITION", mFinalPos))
    {
        pMachine->submitEvent("abort");
        return;
    }
    //getEltFloat("results", "pos")->setValue(mFinalPos, true);
    pMachine->submitEvent("RequestExposureBestDone");
}

void Focus::SMComputeResult()
{
    //sendMessage("SMComputeResult");
    double ech = getSampling();
    bool const sharp = getBool("focusanalysis", "usesharpness");
    double finalQuality = sharp ? _sharpnessQuality : (_solver.HFRavg * ech);
    double finalQualityDev = sharp ? 0 : (_solver.HFRavgDev * ech);
    int finalStars = sharp ? 0 : static_cast<int>(_solver.stars.size());

    getEltFloat("values", "imgHFR")->setValue(finalQuality, false);
    getEltFloat("values", "imgHFRdev")->setValue(finalQualityDev, true);
    getEltFloat("results", "hfr")->setValue(finalQuality, true);
    //getEltFloat("results", "pos")->setValue(int(_bestposfit), true);

    OST::ImgData dta = getEltImg("image", "image")->value();
    dta.HFRavg = finalQuality;
    dta.HFRavgDev = finalQualityDev;
    dta.starsCount = finalStars;
    getEltImg("image", "image")->setValue(dta, true);

    // what should i do here ?
    pMachine->submitEvent("ComputeResultDone");
    getEltPrg("progress", "global")->setPrgValue(100, true);
    getEltPrg("progress", "global")->setDynLabel("Finished", true);

    getProperty("zones")->clearGrid();

    for (int i = 0; i < mZoning * mZoning; i++)
    {
        if ((mZoning != 2) && (mZoning != 3))
        {
            getEltString("zones", "zone")->setValue(QString::number(i + 1), false);
        }
        if (mZoning == 2)
        {
            if (i == 0) getEltString("zones", "zone")->setValue("Upper left", false);
            if (i == 1) getEltString("zones", "zone")->setValue("Upper right", false);
            if (i == 2) getEltString("zones", "zone")->setValue("Lower left", false);
            if (i == 3) getEltString("zones", "zone")->setValue("Lower right", false);
        }
        if (mZoning == 3)
        {
            if (i == 0) getEltString("zones", "zone")->setValue("Upper left", false);
            if (i == 1) getEltString("zones", "zone")->setValue("Upper middle", false);
            if (i == 2) getEltString("zones", "zone")->setValue("Upper right", false);
            if (i == 3) getEltString("zones", "zone")->setValue("Midle left", false);
            if (i == 4) getEltString("zones", "zone")->setValue("Center", false);
            if (i == 5) getEltString("zones", "zone")->setValue("Middle right", false);
            if (i == 6) getEltString("zones", "zone")->setValue("Lower left", false);
            if (i == 7) getEltString("zones", "zone")->setValue("Lower middle", false);
            if (i == 8) getEltString("zones", "zone")->setValue("Lower right", false);
        }


        getEltFloat("zones", "bestpos")->setValue(_zoneBestposfit[i], false);
        getProperty("zones")->push();
    }

    getProperty("parms")->enable();
    getProperty("devices")->enable();
    getProperty("focusmechanics")->enable();
    getProperty("focusanalysis")->enable();
    enableFocusControls();

    // Tilt heatmap image
    if (mZoning >= 2)
    {
        double minPos =  std::numeric_limits<double>::max();
        double maxPos = -std::numeric_limits<double>::max();
        for (int i = 0; i < mZoning * mZoning; i++)
        {
            if (_zoneBestposfit[i] != 0)
            {
                minPos = std::min(minPos, _zoneBestposfit[i]);
                maxPos = std::max(maxPos, _zoneBestposfit[i]);
            }
        }

        // Cell size preserving sensor aspect ratio
        // Target: long side ~480px, but ensure short side >= 40px/cell
        FITSImage::Statistic lastStats = mAnalysisImage ? mAnalysisImage->getStats() : FITSImage::Statistic();
        int imgW      = (lastStats.width  > 0) ? lastStats.width  : mZoning;
        int imgH      = (lastStats.height > 0) ? lastStats.height : mZoning;
        double scl    = 480.0 / std::max(imgW, imgH);
        double minScl = 40.0  * mZoning / std::min(imgW, imgH);
        scl           = std::max(scl, minScl);
        int cellW     = std::max(1, (int)(imgW * scl / mZoning));
        int cellH     = std::max(1, (int)(imgH * scl / mZoning));
        int iw        = cellW * mZoning;
        int ih        = cellH * mZoning;
        int fontSz    = std::max(8, std::min(cellW, cellH) / 8);

        QImage tiltImage(iw, ih, QImage::Format_RGB32);
        tiltImage.fill(Qt::black);
        QPainter painter(&tiltImage);
        painter.setRenderHint(QPainter::Antialiasing, false);

        for (int row = 0; row < mZoning; row++)
        {
            for (int col = 0; col < mZoning; col++)
            {
                double val = _zoneBestposfit[row * mZoning + col];
                QRect cell(col * cellW, row * cellH, cellW, cellH);

                if (val == 0 || maxPos <= minPos)
                {
                    painter.fillRect(cell, QColor(80, 80, 80));
                }
                else
                {
                    double t = (val - minPos) / (maxPos - minPos);
                    // Blue (min) → Cyan → Green → Yellow → Red (max)
                    QColor color = QColor::fromHsvF(0.666 * (1.0 - t), 1.0, 1.0);
                    painter.fillRect(cell, color);
                }

                // Zone value label
                painter.setPen(Qt::white);
                QFont font = painter.font();
                font.setPixelSize(fontSz);
                font.setBold(true);
                painter.setFont(font);
                painter.drawText(cell, Qt::AlignCenter, QString::number((int)val));

                // Cell border
                painter.setPen(QPen(Qt::black, 2));
                painter.drawRect(cell);
            }
        }
        painter.end();

        QString file = getModuleName() + getString("devices", "camera") + "rawTilt.jpeg";
        atomicSaveJpeg(tiltImage, getWebroot() + "/" + file, 40);
        logInfo("Tilt heatmap saved (range: %1 - %2 steps)", {(int)minPos, (int)maxPos});
        dta.mAlternates.clear();
        dta.mAlternates.append(file);
        getEltImg("image", "image")->setValue(dta, false);

        // Bilinear interpolation image
        // Zone (col, row) is treated as a control point at pixel center (col*cellW + cellW/2, row*cellH + cellH/2)
        // Invalid zones (bestposfit==0) fall back to _bestposfit
        auto zoneVal = [&](int col, int row) -> double
        {
            col = std::clamp(col, 0, mZoning - 1);
            row = std::clamp(row, 0, mZoning - 1);
            double v = _zoneBestposfit[row * mZoning + col];
            return (v != 0) ? v : _bestposfit;
        };

        QImage tiltInterp(iw, ih, QImage::Format_RGB32);

        for (int py = 0; py < ih; py++)
        {
            for (int px = 0; px < iw; px++)
            {
                // Map pixel center to zone-grid coordinates (zone centers at 0,1,...,mZoning-1)
                double zx = (px + 0.5) / cellW - 0.5;
                double zy = (py + 0.5) / cellH - 0.5;

                int c0 = (int)std::floor(zx);
                int r0 = (int)std::floor(zy);
                double fx = zx - c0;
                double fy = zy - r0;

                double v = (1 - fx) * (1 - fy) * zoneVal(c0,   r0)
                           +    fx * (1 - fy) * zoneVal(c0 + 1, r0)
                           + (1 - fx) *   fy  * zoneVal(c0,   r0 + 1)
                           +    fx *   fy  * zoneVal(c0 + 1, r0 + 1);

                double t = (maxPos > minPos) ? std::clamp((v - minPos) / (maxPos - minPos), 0.0, 1.0) : 0.5;
                tiltInterp.setPixel(px, py, QColor::fromHsvF(0.666 * (1.0 - t), 1.0, 1.0).rgb());
            }
        }

        // Overlay zone borders and values on the interpolated image
        QPainter painterInterp(&tiltInterp);
        painterInterp.setRenderHint(QPainter::Antialiasing, false);
        QFont font = painterInterp.font();
        font.setPixelSize(fontSz);
        font.setBold(true);
        painterInterp.setFont(font);
        for (int row = 0; row < mZoning; row++)
        {
            for (int col = 0; col < mZoning; col++)
            {
                QRect cell(col * cellW, row * cellH, cellW, cellH);
                double val = _zoneBestposfit[row * mZoning + col];
                painterInterp.setPen(Qt::white);
                painterInterp.drawText(cell, Qt::AlignCenter, QString::number((int)val));
                painterInterp.setPen(QPen(QColor(0, 0, 0, 120), 1));
                painterInterp.drawRect(cell);
            }
        }
        painterInterp.end();

        file = getModuleName() + getString("devices", "camera") + "localTiltLinear.jpeg";
        atomicSaveJpeg(tiltInterp, getWebroot() + "/" + file, 40);
        dta.mAlternates.append(file);
        getEltImg("image", "image")->setValue(dta, false);

        // Global plane fit: z = c[0] + c[1]*col + c[2]*row  (least squares over all valid zones)
        QList<int> validIdx;
        for (int i = 0; i < mZoning * mZoning; i++)
            if (_zoneBestposfit[i] != 0) validIdx.append(i);

        if (validIdx.size() >= 3)
        {
            int n = validIdx.size();
            gsl_matrix *X   = gsl_matrix_alloc(n, 3);
            gsl_vector *zv  = gsl_vector_alloc(n);
            gsl_vector *c   = gsl_vector_alloc(3);
            gsl_matrix *cov = gsl_matrix_alloc(3, 3);
            double chisq;

            for (int k = 0; k < n; k++)
            {
                int col = validIdx[k] % mZoning;
                int row = validIdx[k] / mZoning;
                gsl_matrix_set(X, k, 0, 1.0);
                gsl_matrix_set(X, k, 1, col);
                gsl_matrix_set(X, k, 2, row);
                gsl_vector_set(zv, k, _zoneBestposfit[validIdx[k]]);
            }

            gsl_multifit_linear_workspace *ws = gsl_multifit_linear_alloc(n, 3);
            gsl_multifit_linear(X, zv, c, cov, &chisq, ws);

            double c0 = gsl_vector_get(c, 0);
            double c1 = gsl_vector_get(c, 1); // gradient X (steps/zone)
            double c2 = gsl_vector_get(c, 2); // gradient Y (steps/zone)
            logInfo("Global tilt plane: gradX=%1 steps/zone  gradY=%2 steps/zone", {c1, c2});

            // Color scale = plane range over the full image extent (corners)
            double zxMin = -0.5,               zxMax = mZoning - 0.5;
            double zyMin = -0.5,               zyMax = mZoning - 0.5;
            double planMin = std::min({c0 + c1 * zxMin + c2 * zyMin,
                                       c0 + c1 * zxMax + c2 * zyMin,
                                       c0 + c1 * zxMin + c2 * zyMax,
                                       c0 + c1 * zxMax + c2 * zyMax});
            double planMax = std::max({c0 + c1 * zxMin + c2 * zyMin,
                                       c0 + c1 * zxMax + c2 * zyMin,
                                       c0 + c1 * zxMin + c2 * zyMax,
                                       c0 + c1 * zxMax + c2 * zyMax});

            QImage globalTilt(iw, ih, QImage::Format_RGB32);
            for (int py = 0; py < ih; py++)
            {
                for (int px = 0; px < iw; px++)
                {
                    double zx = (px + 0.5) / cellW - 0.5;
                    double zy = (py + 0.5) / cellH - 0.5;
                    double v  = c0 + c1 * zx + c2 * zy;
                    double t  = (planMax > planMin) ? std::clamp((v - planMin) / (planMax - planMin), 0.0, 1.0) : 0.5;
                    globalTilt.setPixel(px, py, QColor::fromHsvF(0.666 * (1.0 - t), 1.0, 1.0).rgb());
                }
            }

            // Overlay zone borders, measured values and residuals
            QPainter painterGT(&globalTilt);
            font.setPixelSize(fontSz);
            painterGT.setFont(font);
            for (int row = 0; row < mZoning; row++)
            {
                for (int col = 0; col < mZoning; col++)
                {
                    QRect cell(col * cellW, row * cellH, cellW, cellH);
                    double val      = _zoneBestposfit[row * mZoning + col];
                    double fitted   = c0 + c1 * col + c2 * row;
                    double residual = (val != 0) ? val - fitted : 0;
                    painterGT.setPen(Qt::white);
                    painterGT.drawText(cell.adjusted(0, 4, 0, -cell.height() / 2),
                                       Qt::AlignCenter, QString::number((int)val));
                    painterGT.setPen(QColor(255, 220, 100));
                    painterGT.drawText(cell.adjusted(0, cell.height() / 2, 0, -4),
                                       Qt::AlignCenter, (residual >= 0 ? "+" : "") + QString::number((int)residual));
                    painterGT.setPen(QPen(QColor(0, 0, 0, 120), 1));
                    painterGT.drawRect(cell);
                }
            }
            painterGT.end();
            QString file = getModuleName() + getString("devices", "camera") + "globalTiltLinear.jpeg";
            atomicSaveJpeg(globalTilt, getWebroot() + "/" + file, 40);
            dta.mAlternates.append(file);
            getEltImg("image", "image")->setValue(dta, false);

            gsl_multifit_linear_free(ws);
            gsl_matrix_free(X);
            gsl_vector_free(zv);
            gsl_vector_free(c);
            gsl_matrix_free(cov);
        }

        // Quadratic surface fit: z = c0 + c1*x + c2*y + c3*x² + c4*y² + c5*x*y
        if (validIdx.size() >= 6)
        {
            int n = validIdx.size();
            gsl_matrix *X   = gsl_matrix_alloc(n, 6);
            gsl_vector *zv  = gsl_vector_alloc(n);
            gsl_vector *c   = gsl_vector_alloc(6);
            gsl_matrix *cov = gsl_matrix_alloc(6, 6);
            double chisq;

            for (int k = 0; k < n; k++)
            {
                double x = validIdx[k] % mZoning;
                double y = validIdx[k] / mZoning;
                gsl_matrix_set(X, k, 0, 1.0);
                gsl_matrix_set(X, k, 1, x);
                gsl_matrix_set(X, k, 2, y);
                gsl_matrix_set(X, k, 3, x * x);
                gsl_matrix_set(X, k, 4, y * y);
                gsl_matrix_set(X, k, 5, x * y);
                gsl_vector_set(zv, k, _zoneBestposfit[validIdx[k]]);
            }

            gsl_multifit_linear_workspace *ws = gsl_multifit_linear_alloc(n, 6);
            gsl_multifit_linear(X, zv, c, cov, &chisq, ws);

            double c0 = gsl_vector_get(c, 0);
            double c1 = gsl_vector_get(c, 1);
            double c2 = gsl_vector_get(c, 2);
            double c3 = gsl_vector_get(c, 3);
            double c4 = gsl_vector_get(c, 4);
            double c5 = gsl_vector_get(c, 5);

            auto quadVal = [&](double x, double y)
            {
                return c0 + c1 * x + c2 * y + c3 * x * x + c4 * y * y + c5 * x * y;
            };

            // Two-pass: first find min/max of the surface over all pixels
            double qMin =  std::numeric_limits<double>::max();
            double qMax = -std::numeric_limits<double>::max();
            for (int py = 0; py < ih; py++)
            {
                for (int px = 0; px < iw; px++)
                {
                    double v = quadVal((px + 0.5) / cellW - 0.5, (py + 0.5) / cellH - 0.5);
                    qMin = std::min(qMin, v);
                    qMax = std::max(qMax, v);
                }
            }

            QImage quadTilt(iw, ih, QImage::Format_RGB32);
            for (int py = 0; py < ih; py++)
            {
                for (int px = 0; px < iw; px++)
                {
                    double v = quadVal((px + 0.5) / cellW - 0.5, (py + 0.5) / cellH - 0.5);
                    double t = (qMax > qMin) ? std::clamp((v - qMin) / (qMax - qMin), 0.0, 1.0) : 0.5;
                    quadTilt.setPixel(px, py, QColor::fromHsvF(0.666 * (1.0 - t), 1.0, 1.0).rgb());
                }
            }

            // Overlay zone borders, measured values and residuals
            QPainter painterQ(&quadTilt);
            font.setPixelSize(fontSz);
            painterQ.setFont(font);
            for (int row = 0; row < mZoning; row++)
            {
                for (int col = 0; col < mZoning; col++)
                {
                    QRect cell(col * cellW, row * cellH, cellW, cellH);
                    double val      = _zoneBestposfit[row * mZoning + col];
                    double fitted   = quadVal(col, row);
                    double residual = (val != 0) ? val - fitted : 0;
                    painterQ.setPen(Qt::white);
                    painterQ.drawText(cell.adjusted(0, 4, 0, -cell.height() / 2),
                                      Qt::AlignCenter, QString::number((int)val));
                    painterQ.setPen(QColor(255, 220, 100));
                    painterQ.drawText(cell.adjusted(0, cell.height() / 2, 0, -4),
                                      Qt::AlignCenter, (residual >= 0 ? "+" : "") + QString::number((int)residual));
                    painterQ.setPen(QPen(QColor(0, 0, 0, 120), 1));
                    painterQ.drawRect(cell);
                }
            }
            painterQ.end();

            file = getModuleName() + getString("devices", "camera") + "globalTiltQuadratic.jpeg";
            atomicSaveJpeg(quadTilt, getWebroot() + "/" + file, 40);
            dta.mAlternates.append(file);
            getEltImg("image", "image")->setValue(dta, true);

            gsl_multifit_linear_free(ws);
            gsl_matrix_free(X);
            gsl_vector_free(zv);
            gsl_vector_free(c);
            gsl_matrix_free(cov);
        }
    }
}




void Focus::SMInitLoopFrame()
{
    //sendMessage("SMInitLoopFrame");
    _loopIteration = 0;
    _loopHFRavg = 99;
    _loopSamples.clear();
    _zoneloopHFRavg.clear();
    _zoneLoopIteration.clear();
    for (int i = 0; i < mZoning * mZoning; i++)
    {
        _zoneloopHFRavg.append(99);
        _zoneLoopIteration.append(0);
        _zonePosvector.append(std::vector<double>());
        _zoneHfdvector.append(std::vector<double>());
    }
    getEltFloat("values", "loopHFRavg")->setValue(_loopHFRavg, true);

    pMachine->submitEvent("InitLoopFrameDone");

}

void Focus::SMComputeLoopFrame()
{
    //sendMessage("SMComputeLoopFrame");
    double ech = getSampling();
    bool const sharp = getBool("focusanalysis", "usesharpness");
    _loopIteration++;
    _loopHFRavg = ((_loopIteration - 1) * _loopHFRavg + (sharp ? _sharpnessQuality : _solver.HFRavg * ech)) /
                  _loopIteration;
    // No per-zone sharpness map (v1) - zones simply stay unpopulated in this
    // mode, same as any other frame without enough data (see SMComputeResult's
    // own "val == 0" fallback on the tilt heatmap).
    if (!sharp)
    {
        for (int i = 0; i < mZoning * mZoning; i++)
        {
            if (_solver.HFRavgZone[i] != 99)
            {
                _zoneloopHFRavg[i] = (_zoneLoopIteration[i] * _zoneloopHFRavg[i] + _solver.HFRavgZone[i] * ech) /
                                     (_zoneLoopIteration[i] + 1);
                _zoneLoopIteration[i]++;

            }
        }
    }
    // One sample per sub-exposure at this focuser position - SMCompute()
    // turns these into a real inter-exposure standard deviation once all
    // of them are in, instead of this function's own imgHFRdev write
    // (removed) just reflecting the last sub-exposure's own intra-image
    // star HFR deviation.
    _loopSamples.push_back(sharp ? _sharpnessQuality : _solver.HFRavg * ech);
    getEltFloat("values", "loopHFRavg")->setValue(_loopHFRavg, true);
    getEltFloat("values", "imgHFR")->setValue(sharp ? _sharpnessQuality : _solver.HFRavg, false);

    //qDebug() << "Loop    " << _loopIteration << "/" << _loopIterations << " = " <<  _solver.HFRavg;


    if (_loopIteration < _loopIterations )
    {
        pMachine->submitEvent("NextFrame");
    }
    else
    {
        pMachine->submitEvent("LoopFrameDone");
    }
}

void Focus::SMAlert()
{
    logError("SMAlert");
    setStateEvent(OST::Error, "error", "SMAlert", "SMAlert");
    pMachine->submitEvent("abort");
}

void Focus::SMFocusDone()
{
    double ech = getSampling();
    bool const sharp = getBool("focusanalysis", "usesharpness");
    double finalQuality = sharp ? _sharpnessQuality : (_solver.HFRavg * ech);
    logInfo("Focus done");
    getEltFloat("results", "hfr")->setValue(finalQuality, true);
    pMachine->stop();
    // This is the normal/success path (ComputeResult's onExit) - the
    // transition right after this function returns enters Final_1, whose
    // own onEntry (SMAbort()) must not treat that as a real abort.
    _normalFocusEnd = true;

    if (_backlashEstimationRunning)
    {
        // Deferred to the next event-loop iteration - we're still on the
        // call stack of this very pMachine's own onExit handler, and the
        // next sweep's startCoarse() deletes pMachine, which a reentrant
        // call from here would do out from under its own stop().
        invokeOnMainThread([this]() { onBacklashSweepDone(); });
        return;
    }

    getProperty("actions")->setState(OST::Ok, true); // this will inform other modules
    getEltBool("actions", "autofocus")->setValue(false, true);
    setStateEvent(OST::Ok, "ready", "focusdone", "focus finished", finalQuality);

}

// Chained from SMFocusDone() while a Backlash estimation run is in
// progress (issue #293) - _bestposfit is this sweep's own fitted best
// position (SMRequestGotoBest() already finalized it, including its
// fallback-to-measured-minimum logic, before this runs).
void Focus::onBacklashSweepDone()
{
    if (!_backlashDownPhase)
    {
        _backlashUpResult = _bestposfit;
        _backlashDownPhase = true;
        logInfo("Backlash estimation - pass %1/%2, down sweep", {_backlashPass, _backlashPasses});
        startCoarse(true);
        return;
    }

    // Both sweeps of this pass covered the same absolute range from
    // opposite ends - the gap between their fitted best positions is the
    // mechanism's real backlash for this pass.
    double gap = _backlashUpResult - _bestposfit;
    _backlashGaps.append(gap);
    logInfo("Backlash estimation - pass %1/%2 result: up=%3 down=%4 gap=%5",
    {_backlashPass, _backlashPasses, _backlashUpResult, _bestposfit, gap});

    if (_backlashPass < _backlashPasses)
    {
        _backlashPass++;
        _backlashDownPhase = false;
        logInfo("Backlash estimation - pass %1/%2, up sweep", {_backlashPass, _backlashPasses});
        startCoarse(false);
        return;
    }

    double mean = 0;
    for (double g : _backlashGaps) mean += g;
    mean /= _backlashGaps.size();
    double dev = 0;
    if (_backlashGaps.size() > 1)
    {
        for (double g : _backlashGaps) dev += (g - mean) * (g - mean);
        dev = std::sqrt(dev / (_backlashGaps.size() - 1));
        logInfo("Backlash estimation done - mean gap=%1 stddev=%2 over %3 passes (high stddev relative to the mean points to loose/inconsistent backlash rather than a fixed amount of slack)",
        {mean, dev, (int)_backlashGaps.size()});
    }
    else
    {
        logInfo("Backlash estimation done - measured gap=%1", {mean});
    }

    // SMComputeResult() (ComputeResult's onEntry, already run for this
    // last sweep before SMFocusDone()/this function) already re-enabled
    // parms/devices/focusmechanics/focusanalysis/focus controls.
    _backlashEstimationRunning = false;
    getProperty("actions")->setState(OST::Ok, true);
    getEltBool("actions", "backlashestimation")->setValue(false, true);
    setStateEvent(OST::Ok, "ready", "backlashestimationdone", "backlash estimation finished", mean);
}
