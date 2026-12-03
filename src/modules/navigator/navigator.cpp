#include "navigator.h"
#include <QFileInfo>
#include <QPainter>
#include "version.cc"

// RA is circular (0-24h) - a naive subtraction of two RA values lands near
// +/-24h whenever they straddle the 0h/24h boundary, even though the true
// angular separation between them is tiny. Wraps into (-12h, +12h] so "how
// far, and which way" is always the shortest path around the circle -
// Gilles, 2026-10-01: caught via a centering log showing "dRA 24.006794arcs"
// at a 60arcsec tolerance (still triggering a correction loop) - the "24"
// shape of that number, not "arcs" at all despite the label (see
// checkCentering()/correctOffset() below), was the giveaway of an unwrapped
// full-turn artifact hiding a real ~24 arcsec separation.
static double wrapRaHoursDelta(double deltaHours)
{
    while (deltaHours > 12.0) deltaHours -= 24.0;
    while (deltaHours <= -12.0) deltaHours += 24.0;
    return deltaHours;
}

// mWaitingSlew only ever clears on a mount property state change - a
// mount that stops responding mid-slew (dropped connection, stuck motor)
// would otherwise hang the whole centering routine forever. Generous on
// purpose: a last-resort safety net, not a tight operational limit - even
// a slow mount's worst-case slew plus settle time should stay well under
// this.
constexpr int kSlewTimeoutMs = 5 * 60 * 1000;

Navigator *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Navigator *basemodule = new Navigator(name, label, profile, availableModuleLibs);
    return basemodule;
}

Navigator::Navigator(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs),
      mMaxIterations(0),
      mCurrentIteration(0),
      mToleranceArcsec(0.0),
      mTargetRA(0.0),
      mTargetDEC(0.0),
      mTargetRAnow(0.0),
      mTargetDECnow(0.0),
      mWaitingSlew(false),
      mWaitingFilter(false)
{

    loadOstPropertiesFromFile(":navigator.json");

    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Navigator module");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("template", "navigator");


    giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
    giveMeADevice("mount", "Mount", INDI::BaseDevice::TELESCOPE_INTERFACE);
    giveMeMountControls();
    giveMeADevice("gps", "GPS", INDI::BaseDevice::GPS_INTERFACE);
    // Optional: issue #253, lets navigator switch to a known-good filter
    // before solving instead of solving through whatever narrowband filter
    // was left mounted by a previous session.
    giveMeADevice("filter", "Filter wheel", INDI::BaseDevice::FILTER_INTERFACE);
    getEltString("devices", "filter")->setLovConstrained(true);
    getEltString("devices", "filter")->setNullable(true);
    getEltInt("filter", "index")->setLovConstrained(true);
    getEltInt("filter", "index")->setNullable(true);

    defineMeAsNavigator();
    refreshFilterLov();

    // Was unconditional here, ignoring "startup" entirely - now decided by
    // IndiModule::onAfterInit() (indiatstart/devatstart/confsatstart),
    // called after the constructor finishes anyway (Controller::loadModule()/
    // ModuleWorker::start()).

    connect(this, &Navigator::newImage, this, &Navigator::OnNewImage);

    // Issue #277: IndiModule::solveField() owns _solver's connect/disconnect
    // internally and re-emits these once its asynchronous solve settles -
    // connected once here instead of per call, same as Polar. solverLog is
    // a pure logging passthrough, not part of that lifecycle.
    // No more live stellarSolver instance to log from since solveField()
    // moved to a child process (issue #277 follow-up) - OnSolverLog() is
    // kept as a no-op, nothing connects to it anymore.
    connect(this, &IndiModule::fieldSolved, this, &Navigator::OnSucessSolve);
    connect(this, &IndiModule::fieldSolveFailed, this, &Navigator::OnFailSolve);

    mSlewTimeoutTimer = new QTimer(this);
    mSlewTimeoutTimer->setSingleShot(true);
    connect(mSlewTimeoutTimer, &QTimer::timeout, this, &Navigator::OnSlewTimeout);
}

Navigator::~Navigator()
{

}
void Navigator::onExternalEvent(OST::ExtEvent event)
{
    if (event.ev == OST::ExtEvType::DP)
    {
        //logDebug("Message DP %1", {event.prpkey});
    }

    if (event.ev == OST::ExtEvType::SV && event.prpkey == "actions")
    {
        // Issue #237 - none of these 3 buttons ever reflected their own
        // click: the underlying action ran, but the bool's value never
        // changed, unlike every other module's action buttons (focus.cpp/
        // guider.cpp's reference pattern). getEltBool(...)->setValue(true,
        // true) is what actually applies/broadcasts the click - mAutoUpdate
        // defaults to false (ElementBase), so the base class never does
        // this automatically.
        // getBool(event.prpkey, event.eltkey) guards each - onExternalEventBase
        // already applied the incoming value, so this reads exactly what the
        // click just set; without it a toggle-off click (same key, false)
        // re-ran the action too, setValue()'s return never being false for a
        // plain bool.
        if (event.eltkey == "gototarget" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                mState = "running";
                mCurrentIteration = 0;
                mSolveRetryCount = 0;
                // A manual click on the mount controls panel while this
                // routine is in flight would fight its own slews - re-
                // enabled on every path that ends the routine below.
                disableMountControls();
                convertSelection();
                // Load centering parameters from properties
                mMaxIterations = getInt("centeringparams", "maxiterations");
                mToleranceArcsec = getFloat("centeringparams", "tolerance");
                // Store target coordinates for centering loop
                mTargetRAnow = getFloat("selectnow", "RA");
                mTargetDECnow = getFloat("selectnow", "DEC");
                logInfo(QString("Starting goto with centering: max %1 iterations, tolerance %2\"")
                        .arg(mMaxIterations).arg(mToleranceArcsec, 0, 'f', 1));
                initIndi();
                slewToSelection();
            }
        }
        // Issue #297 - same slew as gototarget above, but mState ==
        // "slewing" instead of "running" so onUpdateProperty()'s
        // EQUATORIAL_EOD_COORD handler stops at "slew finished" instead of
        // calling Shoot() - no capture/solve/correct loop afterwards.
        if (event.eltkey == "gotosimple" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                mState = "slewing";
                disableMountControls();
                convertSelection();
                logInfo("Slewing to %1 (no centering)", {getString("target", "targetname")});
                initIndi();
                slewToSelection();
            }
        }
        if (event.eltkey == "abortnavigator" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                releaseSolver();
                mState = "idle";
                mCurrentIteration = 0;
                mSolveRetryCount = 0;
                mWaitingSlew = false;
                mSlewTimeoutTimer->stop();
                getProperty(event.prpkey)->setState(OST::Ok, true);
                // Momentary action, and cancels any in-flight goto too -
                // same reset-both-buttons pattern as OnSucessSolve()'s own
                // completion handling further down.
                getEltBool("actions", "gototarget")->setValue(false, false);
                getEltBool("actions", "gotosimple")->setValue(false, false);
                enableMountControls();
                getEltBool("actions", "abortnavigator")->setValue(false, true);
            }
        }
        if (event.eltkey == "addtoplanner" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                getProperty(event.prpkey)->setState(OST::Ok, true);
                addTargeToPlanner();
                getEltBool(event.prpkey, event.eltkey)->setValue(false, true);
            }
        }
    }

    if (event.ev == OST::ExtEvType::GF && event.prpkey == "results")
    {
        getProperty("results")->fetchLine(event.line);
        QString code = getString("results", "code");
        float ra = getFloat("results", "RA");
        float dec = getFloat("results", "DEC");
        QString ns = getString("results", "NS");
        if (ns == "S") dec = -dec;
        getEltString("target", "targetname")->setValue(code);
        getEltFloat("target", "targetra")->setValue(ra);
        getEltFloat("target", "targetde")->setValue(dec, true);
        convertSelection();
    }

    if (event.ev == OST::ExtEvType::J2 && event.prpkey == "search" && event.eltkey == "name")
    {
        updateSearchList();
    }

    // Issue #297 - same webroot-relative-path convention/validation as
    // Inspector's own fileselect property.
    if (event.ev == OST::ExtEvType::J2 && event.prpkey == "fileselect" && event.eltkey == "name")
    {
        QString relPath = getString("fileselect", "name");
        QString fullPath = getWebroot() + (relPath.startsWith("/") ? relPath : "/" + relPath);
        QString canonicalWebroot = QFileInfo(getWebroot()).canonicalFilePath();
        QString canonicalRequested = QFileInfo(fullPath).canonicalFilePath();
        bool withinWebroot = !canonicalRequested.isEmpty()
                              && (canonicalRequested == canonicalWebroot || canonicalRequested.startsWith(canonicalWebroot + "/"));
        if (!withinWebroot)
        {
            logError("Navigator - file %1 is outside the webroot, aborting", {relPath});
            getProperty("fileselect")->setState(OST::Error, true);
        }
        else
            loadFileForCentering(canonicalRequested);
    }

    // Covers reassigning devices.filter to a device that is already
    // connected (its FILTER_NAME already defined, so no newProperty()/
    // updateProperty() event will ever fire for it again on its own) -
    // same subtlety sequencer.cpp's own onExternalEvent() already handles.
    if (event.prpkey == "devices")
        refreshFilterLov();


    //    if (getModuleName() == e.module)
    //    {
    //        foreach(const QString &keyprop, e.data.keys())
    //        {
    //            foreach(const QString &keyelt, e.data[keyprop].toMap()["elements"].toMap().keys())
    //            {
    //
    //                if (keyprop == "popcat")
    //                {
    //                    if (keyelt == "go")
    //                    {
    //                        if (getEltBool(keyprop, keyelt)->setValue(true, true))
    //                        {
    //                            getProperty(keyprop)->setState(OST::Busy, true);
    //                            /* we should avoid this, and do this in a different thread. We'll see later */
    //                            populateCatalog(":" + getString("popcat", "catlg") + ".txt", getString("popcat", "catlg"));
    //                            getProperty(keyprop)->setState(OST::Ok, true);
    //                        }
    //                    }
    //                    if (keyelt == "catlg")
    //                    {
    //                        QString s = e.data[keyprop].toMap()["elements"].toMap()[keyelt].toString();
    //                        qDebug() << "update catlg " << s;
    //                        getEltString("popcat", "catlg")->setValue(s, true);
    //                        getProperty("popcat")->enable();
    //                    }
    //
    //                }
    //
    //                if (keyprop == "actions")
    //                {
    //                    getProperty(keyprop)->setState(OST::Busy, true);
    //                    if (keyelt == "gototarget")
    //                    {
    //                        mState = "running";
    //                        mCurrentIteration = 0;
    //                        convertSelection();
    //                        // Load centering parameters from properties
    //                        mMaxIterations = getInt("centeringparams", "maxiterations");
    //                        mToleranceArcsec = getFloat("centeringparams", "tolerance");
    //                        // Store target coordinates for centering loop
    //                        mTargetRAnow = getFloat("selectnow", "RA");
    //                        mTargetDECnow = getFloat("selectnow", "DEC");
    //                        logInfo(QString("Starting goto with centering: max %1 iterations, tolerance %2\"")
    //                                .arg(mMaxIterations).arg(mToleranceArcsec, 0, 'f', 1));
    //                        initIndi();
    //                        slewToSelection();
    //                    }
    //                    if (keyelt == "abortnavigator")
    //                    {
    //                        stellarSolver.abort();
    //                        mState = "idle";
    //                        mCurrentIteration = 0;
    //                        getProperty(keyprop)->setState(OST::Ok, true);
    //                    }
    //                    if (keyelt == "addtoplanner")
    //                    {
    //                        addTargeToPlanner();
    //                    }
    //
    //                }
    //            }
    //            if (e.type == "Flselect")
    //            {
    //                double line = e.data[keyprop].toMap()["line"].toDouble();
    //                getProperty("results")->fetchLine(line);
    //                QString code = getString("results", "code");
    //                float ra = getFloat("results", "RA");
    //                float dec = getFloat("results", "DEC");
    //                QString ns = getString("results", "NS");
    //                getEltString("actions", "targetname")->setValue(code);
    //                getEltFloat("actions", "targetra")->setValue(ra);
    //                getEltFloat("actions", "targetde")->setValue(dec, true);
    //                convertSelection();
    //            }
    //        }
    //
    //    }
}

void Navigator::refreshPreview()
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
    dta.isSolved = false;
    // Issue #294 - called from both the main thread (onStretchModeChanged())
    // and this module's own INDI thread (newBLOB()'s loadImageFromBlob
    // afterLoad) - only the final model write needs deferring onto the
    // main thread, the decode/jpeg save above stays where it runs.
    invokeOnMainThread([this, dta]()
    {
        getEltImg("image", "image")->setValue(dta, true);
    });
}

void Navigator::newBLOB(INDI::PropertyBlob pblob)
{
    if (QString(pblob.getDeviceName()) != getString("devices", "camera"))
        return;

    // Issue #294 - mState is also written from onExternalEvent()/
    // OnSucessSolve()/OnFailSolve()/doCapture() (main thread); read it and
    // flip the actions property's state as one step there instead of
    // touching them directly from this (INDI) thread, same reasoning as
    // focus.cpp/sequencer.cpp/guider.cpp's own newBLOB() guards. The heavy
    // decode below still runs on this thread.
    bool centering = invokeOnMainThreadBlocking<bool>([this]()
    {
        bool running = (mState != "idle");
        if (running)
            getProperty("actions")->setState(OST::Idle, true);
        return running;
    });
    if (!centering)
        return;

    loadImageFromBlob(pblob, 64, [this]()
    {
        refreshPreview();
    });

    emit newImage();
}
void Navigator::OnNewImage()
{
    logInfo("Solve new image");
    double ra, dec, pix, ech;
    if (
        !getModNumber(getString("devices", "camera"), "CCD_INFO", "CCD_PIXEL_SIZE", pix)
    )
    {
        logInfo("Can't find camera device %1 solve aborted", {getString("devices", "camera")});
        return;
    }
    ech = 206 * pix / getFloat("optic", "fl");

    if (
        !getModNumber(getString("devices", "mount"), "EQUATORIAL_EOD_COORD", "DEC", dec)
        || !getModNumber(getString("devices", "mount"), "EQUATORIAL_EOD_COORD", "RA", ra)
    )
    {
        logInfo("Can't find mount device %1 solve aborted", {getString("devices", "mount")});
    }
    else
    {
        double wra = ra * 360 / 24;
        double wde = dec;

        solveField([this, wra, wde, ech]()
        {
            SolveFieldRequest req;
            req.indexFolders << "/usr/share/astrometry/";
            req.useScale = true;
            req.scaleLow = ech * 0.8;
            req.scaleHigh = ech * 1.2;
            req.usePosition = true;
            req.searchRaDeg = wra;
            req.searchDecDeg = wde;
            int profile = qBound(0, getInt("centeringparams", "sepprofile"), 7);
            req.params = StellarSolver::getBuiltInProfiles()[profile];
            return req;
        });
    }
}
void Navigator::onNewProperty(INDI::Property property)
{
    if (property.getDeviceName() == getString("devices", "filter") &&
            QString(property.getName()) == "FILTER_NAME")
    {
        refreshFilterLov();
    }
}

void Navigator::onUpdateProperty(INDI::Property property)
{
    //if (mState == "idle") return;

    // FILTER_NAME can be (re)defined once with placeholder names, then
    // updated in place once the driver's saved config actually loads
    // (CONFIG_LOAD, sent right after connect) - same subtlety as
    // sequencer.cpp's own onUpdateProperty(), must not be missed here or
    // filter.index's LOV sticks on stale/placeholder names.
    if (property.getDeviceName() == getString("devices", "filter") &&
            QString(property.getName()) == "FILTER_NAME")
    {
        refreshFilterLov();
        return;
    }

    if (property.getDeviceName() == getString("devices", "filter") &&
            QString(property.getName()) == "FILTER_SLOT" &&
            property.getState() == IPS_OK)
    {
        // Issue #294 - mWaitingFilter is also written from
        // switchFilterIfNeeded() (main thread); check-and-clear it and the
        // doCapture() it gates (itself full of model writes) are moved
        // together onto the main thread instead of touching it directly
        // from here.
        invokeOnMainThread([this]()
        {
            if (!mWaitingFilter)
                return;
            mWaitingFilter = false;
            doCapture();
        });
        return;
    }

    if (strcmp(property.getName(), "CCD1") == 0)
    {
        newBLOB(property);
    }
    if (
        (property.getDeviceName() == getString("devices", "camera"))
        &&  (property.getState() == IPS_ALERT)
    )
    {
        logWarning("cameraAlert");
        emit cameraAlert();
    }
    if (
        (property.getDeviceName() == getString("devices", "gps"))
        &&  (property.getName()   == std::string("GEOGRAPHIC_COORD"))
    )
    {
        // Update GPS Coords
        INDI::PropertyNumber prop = property;
        auto *altW = prop.isValid() ? prop.findWidgetByName("ELEV") : nullptr;
        auto *latW = prop.isValid() ? prop.findWidgetByName("LAT") : nullptr;
        auto *lonW = prop.isValid() ? prop.findWidgetByName("LONG") : nullptr;
        if (altW && latW && lonW)
        {
            double alt = altW->value, lat = latW->value, lon = lonW->value;
            // Issue #294 - defer the model write onto the main thread.
            invokeOnMainThread([this, alt, lat, lon]()
            {
                getEltFloat("gpslocation", "alt")->setValue(alt, false);
                getEltFloat("gpslocation", "lat")->setValue(lat, false);
                getEltFloat("gpslocation", "lon")->setValue(lon, true);
            });
        }
        else logWarning("GEOGRAPHIC_COORD update missing ELEV/LAT/LONG widget, skipping");
    }
    if (
        (property.getDeviceName() == getString("devices", "gps"))
        &&  (property.getName()   == std::string("TIME_UTC"))
    )
    {
        // Update GPS Time and date
        INDI::PropertyText prop = property;
        auto *utcW = prop.isValid() ? prop.findWidgetByName("UTC") : nullptr;
        auto *offsetW = prop.isValid() ? prop.findWidgetByName("OFFSET") : nullptr;
        if (utcW && offsetW)
        {
            QDateTime dt;
            QString strdt = utcW->text;
            QString offset = offsetW->text;
            dt = dt.fromString(strdt, Qt::ISODate);
            // Issue #294 - defer the model write onto the main thread.
            invokeOnMainThread([this, dt, offset]()
            {
                getEltDate("gpstime", "date")->setValue(dt.date(), false);
                getEltTime("gpstime", "time")->setValue(dt.time(), false);
                getEltFloat("gpstime", "offset")->setValue(offset.toFloat(), true);
            });
        }
        else logWarning("TIME_UTC update missing UTC/OFFSET widget, skipping");
    }
    if (
        (property.getDeviceName() == getString("devices", "mount"))
        &&  (property.getName()   == std::string("EQUATORIAL_EOD_COORD"))
        &&  (property.getState() != IPS_BUSY)
    )
    {
        // Issue #294 - mState/mWaitingSlew are also written from
        // onExternalEvent()/correctOffset() (main thread); the whole
        // check-and-react below is moved there as one step instead of
        // reading them directly from this (INDI) thread. Not every driver
        // settles a finished goto on IPS_OK - OnStep's own EqNP goes BUSY
        // -> IDLE whenever tracking isn't resumed after the slew, never
        // touching OK. "no longer BUSY" is the only state transition every
        // driver agrees on; IPS_ALERT is kept separate below since it
        // means the mount reported an actual goto failure (e.g. a limit
        // stop), not a plain finish.
        auto st = property.getState();
        invokeOnMainThread([this, st]()
        {
            // Issue #297 - "slewing" is gotosimple's own state: same slew
            // completion detection as "running" (gototarget), but stops
            // here instead of calling Shoot() - no capture/solve/correct
            // loop for a plain goto.
            bool simple = (mState == "slewing");
            if ((mState != "running" && !simple) || !mWaitingSlew)
                return;
            mWaitingSlew = false;
            mSlewTimeoutTimer->stop();
            if (st == IPS_ALERT)
            {
                logError("Slew failed - mount reported an error");
                getProperty("actions")->setState(OST::Error, true);
                setStateEvent(OST::Error, "error", "slewfailed", "Slew failed");
                getEltBool("actions", simple ? "gotosimple" : "gototarget")->setValue(false, false);
                enableMountControls();
                getEltBool("actions", "abortnavigator")->setValue(false, true);
                mState = "idle";
            }
            else if (simple)
            {
                logInfo("Slew finished (no centering requested)");
                getProperty("actions")->setState(OST::Ok, true);
                setStateEvent(OST::Ok, "ready", "navigatordone", "Navigator done");
                getEltBool("actions", "gotosimple")->setValue(false, false);
                enableMountControls();
                getEltBool("actions", "abortnavigator")->setValue(false, false);
                mState = "idle";
            }
            else
            {
                logInfo("Slew finished");
                Shoot();
            }
        });
    }
}
void Navigator::Shoot()
{
    // Issue #253 - switchFilterIfNeeded() returns true as soon as it has
    // sent FILTER_SLOT: doCapture() then runs once onUpdateProperty() sees
    // that switch reach IPS_OK (mWaitingFilter), not immediately here.
    if (switchFilterIfNeeded())
        return;

    doCapture();
}
bool Navigator::switchFilterIfNeeded()
{
    // Assigning devices.filter IS the opt-in: no separate enable flag.
    QString filterDevice = getString("devices", "filter");
    int targetIndex = getInt("filter", "index");
    if (filterDevice.isEmpty() || targetIndex <= 0)
        return false;

    INDI::BaseDevice dp = getDevice(filterDevice.toStdString().c_str());
    if (!dp.isValid())
    {
        logWarning("Filter wheel %1 is assigned but not reachable - solving through whatever filter is currently mounted", {filterDevice});
        return false;
    }

    INDI::PropertyNumber slot = dp.getNumber("FILTER_SLOT");
    if (!slot.isValid())
    {
        logWarning("FILTER_SLOT is not available on %1 - solving through whatever filter is currently mounted", {filterDevice});
        return false;
    }

    if ((int)slot[0].getValue() == targetIndex)
        return false;

    mWaitingFilter = true;
    logInfo("Switching to filter %1 before solving", {getEltInt("filter", "index")->getLov().value(targetIndex)});
    sendModNewNumber(filterDevice, "FILTER_SLOT", "FILTER_SLOT_VALUE", targetIndex);
    return true;
}
void Navigator::doCapture()
{
    // Issue #287 - `emit abort()` here resolved to the global C abort()
    // (<cstdlib>, not a Qt signal - neither Navigator nor IndiModule
    // declares one), killing the whole ostserver process on a plain
    // capture failure. Replaced with the same error-state + gototarget/
    // abortnavigator reset pattern every other failure path in this file
    // uses (OnFailSolve()'s own comment).
    if (!setFocalLengthAndDiameter())
    {
        logError("Invalid optic focal length/diameter - capture aborted");
        getProperty("actions")->setState(OST::Error, true);
        setStateEvent(OST::Error, "error", "badopticparams", "Invalid optic parameters");
        getEltBool("actions", "gototarget")->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        mCurrentIteration = 0;
        return;
    }
    if (!requestCapture(getString("devices", "camera"), getFloat("parms", "exposure"), getInt("parms", "gain"), getInt("parms",
                        "offset")))
    {
        logError("Capture request failed - centering aborted");
        getProperty("actions")->setState(OST::Error, true);
        setStateEvent(OST::Error, "error", "capturefailed", "Capture request failed");
        getEltBool("actions", "gototarget")->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        mCurrentIteration = 0;
        return;
    }
    getProperty("actions")->setState(OST::Busy, true);
}
void Navigator::initIndi()
{
    connectIndi();
    connectDevice(getString("devices", "camera"));
    connectDevice(getString("devices", "mount"));
    setBLOBMode(B_ALSO, getString("devices", "camera").toStdString().c_str(), nullptr);
    if (getString("devices", "camera") == "CCD Simulator")
    {
        //sendModNewNumber(getString("devices", "camera"), "SIMULATOR_SETTINGS", "SIM_TIME_FACTOR", 0.01 );
    }
    enableDirectBlobAccess(getString("devices", "camera").toStdString().c_str(), nullptr);

    // Update GPS Coords
    // Issue #237 - getProperty() here can return an invalid property
    // (GPS not connected/reachable yet, or the device just doesn't have
    // this property at all) - unlike onUpdateProperty()'s callback, this
    // is a direct fetch with no guarantee the property even exists right
    // now. Same findWidgetByName() nullptr risk as the callback above on
    // top of that.
    INDI::PropertyNumber pn = getDevice(getString("devices", "gps").toStdString().c_str()).getProperty("GEOGRAPHIC_COORD",
                              INDI_NUMBER);
    auto *altW = pn.isValid() ? pn.findWidgetByName("ELEV") : nullptr;
    auto *latW = pn.isValid() ? pn.findWidgetByName("LAT") : nullptr;
    auto *lonW = pn.isValid() ? pn.findWidgetByName("LONG") : nullptr;
    if (altW && latW && lonW)
    {
        getEltFloat("gpslocation", "alt")->setValue(altW->value, false);
        getEltFloat("gpslocation", "lat")->setValue(latW->value, false);
        getEltFloat("gpslocation", "lon")->setValue(lonW->value, true);
    }
    else logWarning("GPS device not reachable or GEOGRAPHIC_COORD not available, skipping position update");
    // Update GPS Time and date
    INDI::PropertyText pt = getDevice(getString("devices", "gps").toStdString().c_str()).getProperty("TIME_UTC", INDI_TEXT);
    auto *utcW = pt.isValid() ? pt.findWidgetByName("UTC") : nullptr;
    auto *offsetW = pt.isValid() ? pt.findWidgetByName("OFFSET") : nullptr;
    if (utcW && offsetW)
    {
        QDateTime dt;
        QString strdt = utcW->text;
        QString offset = offsetW->text;
        dt = dt.fromString(strdt, Qt::ISODate);
        getEltDate("gpstime", "date")->setValue(dt.date(), false);
        getEltTime("gpstime", "time")->setValue(dt.time(), false);
        getEltFloat("gpstime", "offset")->setValue(offset.toFloat(), true);
    }
    else logWarning("GPS device not reachable or TIME_UTC not available, skipping time update");
}
void Navigator::OnSolverLog(QString text)
{
    //logInfo(text);
    //qDebug() << text;
}
void Navigator::OnFailSolve()
{
    // Issue #297 - loadFileForCentering()'s own solve, not the live
    // centering loop: nothing below applies (no live frame, no mount
    // controls disabled, no gototarget/abortnavigator in flight).
    if (mState == "resolvingfile")
    {
        logError("Could not solve file %1", {mFileTargetName});
        getProperty("fileselect")->setState(OST::Error, true);
        mState = "idle";
        return;
    }

    int maxSolveRetries = getInt("centeringparams", "maxsolveretries");
    if (mSolveRetryCount < maxSolveRetries)
    {
        mSolveRetryCount++;
        logWarning("Image NOT solved - retrying capture+solve (%1/%2)", {mSolveRetryCount, maxSolveRetries});
        doCapture();
        return;
    }

    logError("Image NOT solved after %1 retries - Centering aborted", {maxSolveRetries});
    getProperty("actions")->setState(OST::Error, true);
    setStateEvent(OST::Error, "error", "solverfailed", "Solver failed");
    // Issue #237 - same reset OnSucessSolve()'s own success path does
    // further down: an error path left these buttons stuck instead.
    getEltBool("actions", "gototarget")->setValue(false, false);
    enableMountControls();
    getEltBool("actions", "abortnavigator")->setValue(false, true);
    mState = "idle";
    mCurrentIteration = 0;
    mSolveRetryCount = 0;
}
void Navigator::OnSlewTimeout()
{
    bool simple = (mState == "slewing");
    if ((mState != "running" && !simple) || !mWaitingSlew)
        return;
    mWaitingSlew = false;
    logError("Slew timed out after %1 ms - mount never reported it finished", {kSlewTimeoutMs});
    getProperty("actions")->setState(OST::Error, true);
    setStateEvent(OST::Error, "error", "slewtimeout", "Slew timed out");
    getEltBool("actions", simple ? "gotosimple" : "gototarget")->setValue(false, false);
    enableMountControls();
    getEltBool("actions", "abortnavigator")->setValue(false, true);
    mState = "idle";
    mCurrentIteration = 0;
    mSolveRetryCount = 0;
}
void Navigator::OnSucessSolve()
{
    // Get solved coordinates
    auto solution = _solver.solution;
    double solvedRA = solution.ra * 24 / 360;
    double solvedDEC = solution.dec;

    // Issue #297 - same split as OnFailSolve() above: hand the solved
    // position to the normal target slot and stop, instead of running the
    // live checkCentering()/correctOffset()/syncMountIfNeeded() flow below,
    // which assumes a just-captured live frame.
    if (mState == "resolvingfile")
    {
        logInfo("File %1 solved", {mFileTargetName});
        getProperty("fileselect")->setState(OST::Ok, true);
        mState = "idle";
        finishFileResolution(mFileTargetName, solution);
        return;
    }
    // Update image with solve data
    OST::ImgData dta = mAnalysisImage->ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    dta.solverRA = solvedRA;
    dta.solverDE = solvedDEC;
    dta.isSolved = true;
    // Orientation/pixel scale/field size straight from the actual solve -
    // needed by any client-side sky-rendering (e.g. a planetarium view's
    // camera field-of-view overlay), previously computed here but never
    // propagated onto the wire (see notes/NOTES-frontend-ostcore-planetarium.md).
    dta.solverOrientation = solution.orientation;
    dta.solverPixscale = solution.pixscale;
    dta.solverFieldWidth = solution.fieldWidth;
    dta.solverFieldHeight = solution.fieldHeight;
    // Issue #296 - mirror flag, independent of orientation above.
    dta.solverFlipped = (solution.parity == FITSImage::NEGATIVE);
    // Nominal sampling (optic + camera pixel size, see getSampling()) is
    // independent of the solve outcome - refreshed here too since this is
    // already the "new image data" update point, same as every other
    // per-image stat.
    dta.sampling = getSampling();
    getEltImg("image", "image")->setValue(dta, true);

    mCurrentIteration++;

    // Check if centering is satisfactory
    if (checkCentering(solvedRA, solvedDEC, mTargetRA, mTargetDEC))
    {
        logInfo(QString("Centering successful after %1 iteration(s) - within tolerance")
                .arg(mCurrentIteration));
        getProperty("actions")->setState(OST::Ok, true);
        setStateEvent(OST::Ok, "ready", "navigatordone", "Navigator done");
        getEltBool("actions", "gototarget")->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, false);
        getEltBool("actions", "addtoplanner")->setValue(false, true);
        syncMountIfNeeded(solvedRA, solvedDEC);
        mState = "idle";
        mCurrentIteration = 0;
        return;
    }

    // Check max iterations
    if (mCurrentIteration >= mMaxIterations)
    {
        logError(QString("Centering failed after %1 iterations - tolerance not reached")
                 .arg(mMaxIterations));
        getProperty("actions")->setState(OST::Error, true);
        setStateEvent(OST::Error, "error", "navigatorfailed", "Navigator failed");
        // Issue #237 - same reset as the success path and the solver-
        // failed path above.
        getEltBool("actions", "gototarget")->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        mCurrentIteration = 0;
        return;
    }

    // Need correction - continue centering loop
    logInfo(QString("Centering iteration %1/%2 - applying correction")
            .arg(mCurrentIteration).arg(mMaxIterations));
    setStateEvent(OST::Busy, "centering", "correction", "Correction needed");

    correctOffset(solvedRA, solvedDEC);
}
void Navigator::updateSearchList(void)
{
    logInfo("Searching %1", {getString("search", "name")});
    getProperty("results")->clearGrid();
    QList<catalogResult> results;
    searchCatalog(getString("search", "name"), results);
    if (results.count() == 0)
    {
        logWarning("Searching %1 gives no result", {getString("search", "name")});
        return;
    }
    logInfo("Searching %1 gives %2 results", {getString("search", "name"), QString::number(results.count())});

    int max = 20;
    if (max < results.count())
    {
        logWarning("updateSearchList more than %1 objects found, limiting result to %2", {QString::number(max), QString::number(max)});
    }
    else
    {
        max = results.count();
    }

    for (int i = 0; i < max; i++)
    {
        //qDebug() << results[i].name << results[i].RA;
        getEltString("results", "catalog")->setValue(results[i].catalog);
        getEltString("results", "code")->setValue(results[i].code);
        getEltString("results", "NS")->setValue(results[i].NS);
        getEltString("results", "name")->setValue(results[i].name);
        getEltString("results", "alias")->setValue(results[i].alias);
        getEltFloat("results", "RA")->setValue(results[i].RA);
        getEltFloat("results", "DEC")->setValue(results[i].DEC);
        getEltFloat("results", "diam")->setValue(results[i].diam);
        getEltFloat("results", "mag")->setValue(results[i].mag);
        getProperty("results")->push();
    }

}
void Navigator::slewToSelection(void)
{
    // Issue #297 - shared between gototarget (mState "running") and
    // gotosimple (mState "slewing") - each error exit below resets
    // whichever of the two was actually pressed.
    QString goBtn = (mState == "slewing") ? "gotosimple" : "gototarget";
    QString mount = getString("devices", "mount");
    QString cam  = getString("devices", "camera");
    INDI::BaseDevice dp = getDevice(mount.toStdString().c_str());
    if (!dp.isValid())
    {
        logError("Error - unable to find %1 device. Aborting.", {mount});
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        // Issue #237 - same reset as every other terminal path in this
        // file: without it, a goto that fails here before ever reaching
        // a solve leaves gototarget stuck true forever.
        getEltBool("actions", goBtn)->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        return;
    }
    INDI::PropertyNumber prop = dp.getProperty("EQUATORIAL_EOD_COORD");
    if (!prop.isValid())
    {
        logError("Error - unable to find %1/EQUATORIAL_EOD_COORD property. Aborting.", {mount});
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        getEltBool("actions", goBtn)->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        return;
    }
    auto *raW = prop.findWidgetByName("RA");
    auto *decW = prop.findWidgetByName("DEC");
    if (!raW || !decW)
    {
        logError("Error - %1/EQUATORIAL_EOD_COORD missing RA/DEC widget. Aborting.", {mount});
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        getEltBool("actions", goBtn)->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        return;
    }
    raW->value = mTargetRAnow;
    decW->value = mTargetDECnow;

    mWaitingSlew = true;
    mSlewTimeoutTimer->start(kSlewTimeoutMs);
    sendNewNumber(prop);
    logInfo("Slewing to %1", {getString("target", "targetname")});
    setStateEvent(OST::Busy, "slewing", "slew", "Slew");
}
void Navigator::convertSelection(void)
{
    QString code = getString("target", "targetname");
    mTargetRA = getFloat("target", "targetra");
    mTargetDEC = getFloat("target", "targetde");
    double jd = ln_get_julian_from_sys();
    INDI::IEquatorialCoordinates j2000pos;
    INDI::IEquatorialCoordinates observed;
    j2000pos.declination = mTargetDEC;
    j2000pos.rightascension = mTargetRA;

    INDI::J2000toObserved(&j2000pos, jd, &observed);
    mTargetRAnow = observed.rightascension;
    mTargetDECnow = observed.declination;
    getEltString("selectnow", "jd")->setValue(""); // we'll see that later
    getEltString("selectnow", "code")->setValue(code);
    getEltFloat("selectnow", "RA")->setValue(observed.rightascension);
    getEltFloat("selectnow", "DEC")->setValue(observed.declination, true);

}

void Navigator::applyFileTarget(const QString &name, double raHours, double decDeg)
{
    // Issue #297 - same target slot a catalog pick ("results" GF handling
    // above) or a manually entered target already fill - the resolved
    // file's own orientation/pixel scale/field size never reach here, only
    // its sky position: the live centering session that follows uses the
    // currently configured camera/optic for its own hints, exactly as it
    // does for any other target.
    getEltString("target", "targetname")->setValue(name);
    getEltFloat("target", "targetra")->setValue(raHours);
    getEltFloat("target", "targetde")->setValue(decDeg, true);
    convertSelection();
}

void Navigator::finishFileResolution(const QString &name, const FITSImage::Solution &solution)
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    // Issue #297 - shows the loaded file as a sensor-image overlay in the
    // planetarium, exactly like a freshly captured+solved live frame (same
    // "image" property, same frontend code path as templates/navigator.js's
    // own "image" subscriber). Same jpeg-generation step as refreshPreview()
    // - not called directly here, since its own write is deferred
    // (invokeOnMainThread) and would otherwise land AFTER this one despite
    // running first textually, overwriting isSolved back to false.
    QImage rawImage = img->getRawQImage();
    QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
    im.setColorTable(rawImage.colorTable());
    int quality = getInt("imgparms", "jpegquality");
    atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);

    OST::ImgData dta = img->ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    dta.isSolved = true;
    dta.solverRA = solution.ra * 24 / 360;
    dta.solverDE = solution.dec;
    dta.solverOrientation = solution.orientation;
    dta.solverPixscale = solution.pixscale;
    dta.solverFieldWidth = solution.fieldWidth;
    dta.solverFieldHeight = solution.fieldHeight;
    // Issue #296 - mirror flag, independent of orientation above.
    dta.solverFlipped = (solution.parity == FITSImage::NEGATIVE);
    // The file's own true measured scale, not getSampling()'s nominal
    // value from the currently configured camera/optic (unrelated to
    // whatever took this photo) - the overlay needs this photo's real
    // field size/orientation to warp correctly onto the dome.
    dta.sampling = solution.pixscale;
    getEltImg("image", "image")->setValue(dta, true);

    applyFileTarget(name, dta.solverRA, dta.solverDE);
}

void Navigator::loadFileForCentering(const QString &path)
{
    if (!loadImageFromFits(path, nullptr))
    {
        logError("Navigator - failed to load %1", {path});
        getProperty("fileselect")->setState(OST::Error, true);
        return;
    }

    QSharedPointer<fileio> img = currentImage();
    QString name = QFileInfo(path).fileName();

    if (img->getExistingWCS())
    {
        logInfo("File %1 is already solved - using its own WCS", {name});
        getProperty("fileselect")->setState(OST::Ok, true);
        finishFileResolution(name, img->existingWCS);
        return;
    }

    // getSolverOptionsFromFITS() (called by loadImageFromFits() above)
    // already parsed whatever position/scale hints this file's own header
    // provides - its own original optical train, not Navigator's currently
    // configured camera/optic. Absent hints naturally fall back to a blind
    // solve (useScale/usePosition left false below).
    logInfo("File %1 has no WCS yet - solving it%2", {name,
            QString((img->position_given || img->scale_given) ? " using its own header hints" : " blind (no usable header hints found)")});

    mFileTargetName = name;
    mState = "resolvingfile";
    getProperty("fileselect")->setState(OST::Busy, true);

    // solverhost always interprets scaleLow/scaleHigh as arcsec/pixel
    // (libs/solverhost.cpp) - getSolverOptionsFromFITS() can hand back
    // either that or a field-width-in-arcminutes pair depending on which
    // header keys it found (SCALE directly, vs FOCALLEN+PIXSIZE), so the
    // latter needs converting back using this file's own pixel width.
    double scaleLow = img->scale_low;
    double scaleHigh = img->scale_high;
    if (img->scale_given && img->scale_units == SSolver::ARCMIN_WIDTH && img->getStats().width > 0)
    {
        double widthPx = img->getStats().width;
        scaleLow = img->scale_low * 60.0 / widthPx;
        scaleHigh = img->scale_high * 60.0 / widthPx;
    }

    solveField([this, img, scaleLow, scaleHigh]()
    {
        SolveFieldRequest req;
        req.indexFolders << "/usr/share/astrometry/";
        req.useScale = img->scale_given;
        req.scaleLow = scaleLow;
        req.scaleHigh = scaleHigh;
        req.usePosition = img->position_given;
        req.searchRaDeg = img->ra * 15.0;
        req.searchDecDeg = img->dec;
        int profile = qBound(0, getInt("centeringparams", "sepprofile"), 7);
        req.params = StellarSolver::getBuiltInProfiles()[profile];
        return req;
    });
}

bool Navigator::checkCentering(double solvedRA, double solvedDEC, double targetRA, double targetDEC)
{
    // Calculate angular distance in arcseconds. RA delta wrapped to its
    // shortest-path form first (wrapRaHoursDelta()'s own doc comment) -
    // without it, a target near the 0h/24h RA boundary would compute as
    // ~24h/~360deg away from a solve a few arcsec off, permanently failing
    // this check no matter how well centered the mount actually is.
    //double deltaRA = wrapRaHoursDelta(solvedRA - targetRA) * 15 * cos(solvedDEC * M_PI / 180.0) * 3600;
    double deltaRA = wrapRaHoursDelta(solvedRA - targetRA) * 15 * 3600;
    double deltaDEC = (solvedDEC - targetDEC) * 3600 ;

    // Total angular distance in arcseconds
    double distance = sqrt(deltaRA * deltaRA + deltaDEC * deltaDEC);


    // Check tolerance (convert to arcsec from JSON parameter if needed)
    return (distance <= mToleranceArcsec);
}

void Navigator::correctOffset(double solvedRA, double solvedDEC)
{
    // Calculate correction offset (RA in hours, DEC in degrees - the same
    // units EQUATORIAL_EOD_COORD's own widgets use below, so the correction
    // applies directly with no further conversion). RA wrapped to its
    // shortest-path form (wrapRaHoursDelta()'s own doc comment) - without
    // it, straddling the 0h/24h boundary would both log a nonsensical
    // ~24h-shaped "correction" and, worse, actually apply it, slewing the
    // mount nearly a full turn away instead of nudging it by the real,
    // tiny amount.
    //double deltaRA = wrapRaHoursDelta(solvedRA - mTargetRA) * cos(solvedDEC * M_PI / 180.0);
    double deltaRA = wrapRaHoursDelta(solvedRA - mTargetRA);
    double deltaDEC = solvedDEC - mTargetDEC;
    // Logged in actual arcsec (matching checkCentering()'s own units) -
    // previously logged as the raw hours/degrees deltas above while still
    // labelled "arcs", which is what made an unwrapped ~24h RA artifact
    // read as an innocuous-looking "~24 arcsec" in the log.
    logInfo("Offset correction : dRA %1arcs dDEC %2arcs", {deltaRA * 15 * 3600, deltaDEC * 3600});

    // Get current mount position
    QString mount = getString("devices", "mount");
    INDI::BaseDevice dp = getDevice(mount.toStdString().c_str());
    if (!dp.isValid())
    {
        logError("Error - unable to find %1 device for correction.", {mount});
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        // Issue #237 - same reset as every other terminal path in this
        // file: without it, a correction that fails here mid-centering-loop
        // leaves gototarget stuck true forever.
        getEltBool("actions", "gototarget")->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        return;
    }

    INDI::PropertyNumber prop = dp.getProperty("EQUATORIAL_EOD_COORD");
    if (!prop.isValid())
    {
        logError("Error - unable to find mount coordinates for correction.");
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        getEltBool("actions", "gototarget")->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        return;
    }

    auto *raW = prop.findWidgetByName("RA");
    auto *decW = prop.findWidgetByName("DEC");
    if (!raW || !decW)
    {
        logError("Error - mount EQUATORIAL_EOD_COORD missing RA/DEC widget for correction.");
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        getEltBool("actions", "gototarget")->setValue(false, false);
        enableMountControls();
        getEltBool("actions", "abortnavigator")->setValue(false, true);
        mState = "idle";
        return;
    }

    // Send corrected position to mount (RA in hours, DEC in degrees). RA
    // re-wrapped into [0,24) after the subtraction - deltaRA is now at most
    // 12h in magnitude (wrapRaHoursDelta() above), but the mount's own
    // current RA minus/plus that can still land just outside [0,24) right
    // at the boundary.
    double newRA = raW->value - deltaRA;
    if (newRA < 0.0) newRA += 24.0;
    if (newRA >= 24.0) newRA -= 24.0;
    raW->value = newRA;
    decW->value = decW->value - deltaDEC;
    mWaitingSlew = true;
    mSlewTimeoutTimer->start(kSlewTimeoutMs);
    sendNewNumber(prop);

    // Mount will trigger updateProperty when slew is complete
    // which will call Shoot() again for next iteration
}
void Navigator::syncMountIfNeeded(double solvedRA, double solvedDEC)
{
    if (!getBool("centeringparams", "syncafter")) return;

    setStateEvent(OST::Busy, "synchronise", "syncrequest", "Sync requested");
    // Get mount device
    QString mount = getString("devices", "mount");
    INDI::BaseDevice dp = getDevice(mount.toStdString().c_str());
    if (!(dp.getDriverInterface() & INDI::BaseDevice::TELESCOPE_INTERFACE))
    {
        logError("Device %1 has no telescope interface", {mount});
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        return;
    }

    if (!sendModNewSwitch(mount, "ON_COORD_SET", "SYNC", ISS_ON)) return;

    INDI::PropertyNumber prop = dp.getProperty("EQUATORIAL_EOD_COORD");
    if (!prop.isValid())
    {
        logError("Error - unable to find %1 / EQUATORIAL_EOD_COORD property. Aborting.", {mount});
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        return;
    }
    auto *raW = prop.findWidgetByName("RA");
    auto *decW = prop.findWidgetByName("DEC");
    if (!raW || !decW)
    {
        logError("Error - %1/EQUATORIAL_EOD_COORD missing RA/DEC widget. Aborting.", {mount});
        setStateEvent(OST::Error, "error", "devicefailed", "Device failed");
        return;
    }

    double jd = ln_get_julian_from_sys();
    INDI::IEquatorialCoordinates j2000pos;
    INDI::IEquatorialCoordinates observed;
    j2000pos.rightascension = solvedRA;
    j2000pos.declination = solvedDEC;
    INDI::J2000toObserved(&j2000pos, jd, &observed);

    decW->value = observed.declination;
    raW->value = observed.rightascension;
    sendNewNumber(prop);

    //restore slew
    if (!sendModNewSwitch(mount, "ON_COORD_SET", "SLEW", ISS_ON)) return;

    logInfo("Mount successfully synchronized with solved field");

    setStateEvent(OST::Ok, "ready", "syncdone", "Mount synchronized");
}
void Navigator::addTargeToPlanner()
{
    //{"evt":"Flcreate","mod":"Planner","dta":{"planning":{"elements":{"object":"TT","ra":10,"dec":20,"profile":"default"}}}}
    QVariantMap eltData;
    eltData["object"] = getString("target", "targetname");
    eltData["ra"] = getFloat("target", "targetra");
    eltData["dec"] = getFloat("target", "targetde");
    // Was hardcoded "default" - the UI now lets the user pick a real
    // Sequencer profile before sending this (front/js/templates/
    // navigator.js's own profile-picker dialog), falling back to
    // "default" only if that field was left empty.
    QString profile = getString("target", "targetprofile");
    if (profile.isEmpty()) profile = "default";
    eltData["profile"] = profile;
    logInfo("Current target sent to %1", {getString("slaves", "plannermodule")});

    otherModuleCreateLine(getString("slaves", "plannermodule"), "planning", eltData);

}

void Navigator::refreshFilterLov()
{
    // Issue #294 - called from this module's own INDI thread (onNewProperty()/
    // onUpdateProperty()) as well as the main thread (onExternalEvent()) -
    // the whole body is deferred unconditionally, same reasoning as
    // IndiModule::refreshDeviceslovs(). lovClear()/lovAdd() mutate the
    // element directly, with no synchronization against the main thread's
    // own concurrent JSON serialization of that same element.
    invokeOnMainThread([this]()
    {
        // Always clear first: a filter device that was unassigned or went
        // invalid must not leave stale filter names in the LOV (same reasoning
        // as sequencer.cpp's own refreshFilterLov()).
        getEltInt("filter", "index")->lovClear();

        INDI::BaseDevice dp = getDevice(getString("devices", "filter").toStdString().c_str());
        if (!dp.isValid())
            return;

        INDI::PropertyText txt = dp.getText("FILTER_NAME");
        if (!txt.isValid())
            return;

        for (unsigned int i = 0; i < txt.count(); i++)
        {
            // INDI FILTER_SLOT is 1-based: slot i+1 is named by FILTER_NAME's
            // i-th (0-based) text element.
            getEltInt("filter", "index")->lovAdd((int)(i + 1), txt[i].getText());
        }
    });
}
