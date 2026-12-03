#include "polar.h"
#include "rotations.h"
#include <QPainter>
#include "version.cc"

Polar *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Polar *basemodule = new Polar( name,  label,  profile,  availableModuleLibs);
    return basemodule;
}
Polar::Polar(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)
{

    giveMeAnActions();
    loadOstPropertiesFromFile(":polar.json");

    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("description", "Polar assistant");
    setMetadata("template", "polar");

    giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
    giveMeADevice("mount", "Mount", INDI::BaseDevice::TELESCOPE_INTERFACE);
    giveMeADevice("gps", "GPS", INDI::BaseDevice::GPS_INTERFACE);
    giveMeAParms("exposure");
    defineMeAsImager();

    auto* b = new OST::ElementBool("start", "Start", "0", "");
    b->setDirectEdit(true);
    getProperty("actions")->addElt( b);
    b = new OST::ElementBool("abort", "Abort", "2", "");
    b->setDirectEdit(true);
    getProperty("actions")->addElt( b);
    b = new OST::ElementBool("test", "Test", "4", "");
    b->setDirectEdit(true);
    getProperty("actions")->addElt( b);


    buildStateMachine();

    // Pure logging passthrough, not part of the success/fail lifecycle
    // IndiModule::solveField() owns - connected once instead of per call.
    // No more live stellarSolver instance to log from since solveField()
    // moved to a child process (issue #277 follow-up) - OnSolverLog() is
    // kept as a no-op, nothing connects to it anymore.
}
Polar::~Polar()
{

}
void Polar::onExternalEvent(OST::ExtEvent event)
{
    // onExternalEventBase already applied the incoming SV value before this
    // runs - getBool() below reads exactly what this click just set, so a
    // toggle-off click (same key, false) doesn't re-run the action below
    // (setValue()'s return only reflects min/max validity, never false for
    // a plain bool, so a key match alone used to be enough to fire these).
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "actions")
    {
        if (event.eltkey == "start" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                setStateEvent(OST::Busy, "running", "start", "polar alignment started");
                connectIndi();
                connectDevice(getString("devices", "camera"));
                connectDevice(getString("devices", "mount"));
                connectDevice(getString("devices", "gps"));
                setBLOBMode(B_ALSO, getString("devices", "camera").toStdString().c_str(), nullptr);
                if (getString("devices", "camera") == "CCD Simulator")
                {
                    //sendModNewNumber(getString("devices", "camera"), "SIMULATOR_SETTINGS", "SIM_TIME_FACTOR", 0.01 );
                }
                //sendModNewNumber(getString("devices", "camera"), "SIMULATOR_SETTINGS", "SIM_TIME_FACTOR", 0.01 );
                enableDirectBlobAccess(getString("devices", "camera").toStdString().c_str(), nullptr);

                _machine.start();
            }
        }
        if (event.eltkey == "abort" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                setStateEvent(OST::Ok, "idle", "abort", "polar alignment aborted");
                emit Abort();
            }
        }
        if (event.eltkey == "test" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                setStateEvent(OST::Busy, "testing", "test", "polar alignment test started");
                SMComputeFinal();
            }
        }
    }

}


void Polar::updateProperty(INDI::Property property)
{
    // Chain up: IndiModule::updateProperty() refreshes devices.*'s own LOV
    // on a CONNECTION change (issue #231) - overriding this method
    // entirely, as this one does, otherwise silently skips that. Kept
    // ahead of the early return below so it still runs while idle.
    IndiModule::updateProperty(property);

    if (strcmp(property.getName(), "CCD1") == 0)
    {
        newBLOB(property);
    }
    if (
        (property.getDeviceName() == getString("devices", "mount"))
        &&  (property.getName()   == std::string("EQUATORIAL_EOD_COORD"))
    )
    {
        // Issue #294 - _machine.isRunning()/_slewing are also touched
        // from the main thread (the state machine itself runs there, and
        // SMRequestMove() resets _slewing) - the whole check-and-react is
        // moved there as one step instead of reading/writing them
        // directly from this (INDI) thread.
        IPState st = property.getState();
        invokeOnMainThread([this, st]()
        {
            if (!_machine.isRunning())
                return;
            if (st == IPS_BUSY)
            {
                _slewing = true;
            }
            if (st == IPS_OK && _slewing)
            {
                _slewing = false;
                //logInfo("MoveDone");
                emit MoveDone();
            }
        });
    }
    if (
        (property.getDeviceName() == getString("devices", "camera"))
        &&  (property.getName()   == std::string("CCD_FRAME_RESET"))
        &&  (property.getState() == IPS_OK)
    )
    {
        invokeOnMainThread([this]()
        {
            if (!_machine.isRunning())
                return;
            logInfo("FrameResetDone");
            emit FrameResetDone();
        });
    }
}
void Polar::refreshPreview()
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    QImage rawImage = img->getRawQImage();
    QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
    im.setColorTable(rawImage.colorTable());
    _lastRawImage = im;  // keep a copy for error overlay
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

void Polar::newBLOB(INDI::PropertyBlob  bp)
{
    if (QString(bp.getDeviceName()) != getString("devices", "camera"))
        return;

    // Issue #294 - _machine.isRunning() is also touched from the main
    // thread (the state machine itself runs there); read it as one step
    // via invokeOnMainThreadBlocking instead of calling it directly from
    // this (INDI) thread, same reasoning as every other module's own
    // newBLOB() guard. The heavy decode below still runs on this thread.
    bool running = invokeOnMainThreadBlocking<bool>([this]()
    {
        return _machine.isRunning();
    });
    if (!running)
        return;

    loadImageFromBlob(bp, 64, [this]()
    {
        refreshPreview();
    });
    emit ExposureDone();
}
void Polar::buildStateMachine(void)
{
    auto *Abort = new QState();
    auto *Polar = new QState();
    auto *End   = new QFinalState();

    auto *InitInit             = new QState(Polar);
    auto *RequestFrameReset    = new QState(Polar);
    auto *WaitFrameReset       = new QState(Polar);
    auto *RequestExposure      = new QState(Polar);
    auto *WaitExposure         = new QState(Polar);
    auto *FindStars            = new QState(Polar);
    auto *Compute              = new QState(Polar);
    auto *RequestMove          = new QState(Polar);
    auto *WaitMove             = new QState(Polar);
    auto *FinalCompute         = new QState(Polar);
    // Correction loop states (single-shot, no mount moves)
    auto *CorrExposure         = new QState(Polar);
    auto *CorrWaitExposure     = new QState(Polar);
    auto *CorrFindStars        = new QState(Polar);
    auto *CorrCompute          = new QState(Polar);

    connect(InitInit,      &QState::entered, this, &Polar::SMInit);
    connect(RequestFrameReset, &QState::entered, this, &Polar::SMRequestFrameReset);
    connect(RequestExposure,   &QState::entered, this, &Polar::SMRequestExposure);
    connect(RequestMove,       &QState::entered, this, &Polar::SMRequestMove);
    connect(FindStars,         &QState::entered, this, &Polar::SMFindStars);
    connect(Compute,           &QState::entered, this, &Polar::SMCompute);
    connect(FinalCompute,      &QState::entered, this, &Polar::SMComputeFinal);
    connect(CorrExposure,      &QState::entered, this, &Polar::SMRequestExposure);
    connect(CorrFindStars,     &QState::entered, this, &Polar::SMFindStars);
    connect(CorrCompute,       &QState::entered, this, &Polar::SMCorrCompute);
    connect(Abort,             &QState::entered, this, &Polar::SMAbort);

    Polar->               addTransition(this, &Polar::Abort, Abort);
    Abort->               addTransition(this, &Polar::AbortDone, End);

    // Calibration sequence (3 shots with mount moves)
    InitInit->            addTransition(this, &Polar::InitDone,             RequestFrameReset);
    RequestFrameReset->   addTransition(this, &Polar::RequestFrameResetDone, WaitFrameReset);
    WaitFrameReset->      addTransition(this, &Polar::FrameResetDone,       RequestExposure);
    RequestExposure->     addTransition(this, &Polar::RequestExposureDone,  WaitExposure);
    WaitExposure->        addTransition(this, &Polar::ExposureDone,         FindStars);
    FindStars->           addTransition(this, &Polar::FindStarsDone,        Compute);
    FindStars->           addTransition(this, &Polar::FindStarsFailed,      Abort);
    Compute->             addTransition(this, &Polar::ComputeDone,          RequestMove);
    Compute->             addTransition(this, &Polar::PolarDone,            FinalCompute);
    RequestMove->         addTransition(this, &Polar::RequestMoveDone,      WaitMove);
    WaitMove->            addTransition(this, &Polar::MoveDone,             RequestExposure);

    // After calibration: enter continuous correction loop (no mount moves)
    FinalCompute->        addTransition(this, &Polar::ComputeFinalDone,     CorrExposure);
    CorrExposure->        addTransition(this, &Polar::RequestExposureDone,  CorrWaitExposure);
    CorrWaitExposure->    addTransition(this, &Polar::ExposureDone,         CorrFindStars);
    CorrFindStars->       addTransition(this, &Polar::FindStarsDone,        CorrCompute);
    CorrFindStars->       addTransition(this, &Polar::FindStarsFailed,      CorrExposure);
    CorrCompute->         addTransition(this, &Polar::CorrComputeDone,      CorrExposure);

    Polar->setInitialState(InitInit);

    _machine.addState(Polar);
    _machine.addState(Abort);
    _machine.addState(End);
    _machine.setInitialState(Polar);


}
void Polar::SMInit()
{
    logInfo("SMInit");

    /* get mount DEC */
    if (!getModNumber(getString("devices", "mount"), "EQUATORIAL_EOD_COORD", "DEC", _mountDEC))
    {
        emit Abort();
        return;
    }

    /* get mount RA */
    if (!getModNumber(getString("devices", "mount"), "EQUATORIAL_EOD_COORD", "RA", _mountRA))
    {
        emit Abort();
        return;
    }

    /* get pixel size */
    if (!getModNumber(getString("devices", "camera"), "CCD_INFO", "CCD_PIXEL_SIZE", _pixelSize))
    {
        emit Abort();
        return;
    }

    /* get ccd width */
    if (!getModNumber(getString("devices", "camera"), "CCD_INFO", "CCD_MAX_X", _ccdX))
    {
        emit Abort();
        return;
    }

    /* get ccd height */
    if (!getModNumber(getString("devices", "camera"), "CCD_INFO", "CCD_MAX_Y", _ccdY))
    {
        emit Abort();
        return;
    }

    _focalLength = getFloat("optic", "fl");
    _ccdSampling = getSampling();
    _ccdFov = sqrt(square(_ccdX) + square(_ccdY)) * _ccdSampling;

    /* get mount Pier position  */
    if (!getModSwitch(getString("devices", "mount"), "TELESCOPE_PIER_SIDE", "PIER_WEST", _mountPointingWest))
    {
        emit Abort();
        return;
    }

    /* get observer GPS position from mount */
    if (!getModNumber(getString("devices", "gps"), "GEOGRAPHIC_COORD", "LAT", _observerLat))
    {
        logWarning("Cannot read observer latitude from mount (GEOGRAPHIC_COORD/LAT)");
        emit Abort();
        return;
    }
    if (!getModNumber(getString("devices", "gps"), "GEOGRAPHIC_COORD", "LONG", _observerLon))
    {
        logWarning("Cannot read observer longitude from mount (GEOGRAPHIC_COORD/LONG)");
        emit Abort();
        return;
    }
    logInfo("Observer position: lat=%1 lon=%2", {QString::number(_observerLat), QString::number(_observerLon)});

    _itt = 0;
    _ra0 = 0;
    _de0 = 0;
    _t0 = 0;
    _ra1 = 0;
    _de1 = 0;
    _t1 = 0;
    _ra2 = 0;
    _de2 = 0;
    _t2 = 0;

    getEltFloat("values", "ra0")->setValue(_ra0, false);
    getEltFloat("values", "de0")->setValue(_de0, false);
    getEltFloat("values", "t0")->setValue(_t0, false);
    getEltFloat("values", "ra1")->setValue(_ra1, false);
    getEltFloat("values", "de1")->setValue(_de1, false);
    getEltFloat("values", "t1")->setValue(_t1, false);
    getEltFloat("values", "ra2")->setValue(_ra2, false);
    getEltFloat("values", "de2")->setValue(_de2, false);
    getEltFloat("values", "t2")->setValue(_t2, true);

    _erraz = 0;
    _erralt = 0;
    _errtot = 0;

    getEltFloat("errors", "erraz")->setValue(_erraz, false);
    getEltFloat("errors", "erralt")->setValue(_erralt, false);
    getEltFloat("errors", "errtot")->setValue(_errtot, false);
    getEltFloat("errors", "errazmn")->setValue(_erraz * 60, false);
    getEltFloat("errors", "erraltmn")->setValue(_erralt * 60, false);
    getEltFloat("errors", "errtotmn")->setValue(_errtot * 60, true);

    emit InitDone();
}
void Polar::SMRequestFrameReset()
{
    logInfo("SMRequestFrameReset");
    if (!frameReset(getString("devices", "camera")))
    {
        emit Abort();
        return;
    }
    emit RequestFrameResetDone();
}
void Polar::SMRequestExposure()
{
    logInfo("SMRequestExposure");
    getEltLight("states", "idle")->setValue(OST::Idle, false);
    getEltLight("states", "moving")->setValue(OST::Idle, false);
    getEltLight("states", "shooting")->setValue(OST::Busy, false);
    getEltLight("states", "solving")->setValue(OST::Idle, false);
    getEltLight("states", "compute")->setValue(OST::Idle, true);

    double t = QDateTime::currentMSecsSinceEpoch() + _exposure * 500.0;  // mid-exposure estimate

    if (_itt == 0)
    {
        _t0 = t;
    }
    if (_itt == 1)
    {
        _t1 = t;
    }
    if (_itt == 2)
    {
        _t2 = t;
    }

    if (!requestCapture(getString("devices", "camera"), _exposure, getInt("parms", "gain"), getInt("parms", "offset")))
    {
        emit Abort();
        return;
    }
    emit RequestExposureDone();
}
void Polar::SMRequestMove()
{
    logInfo("SMRequestMove");
    getEltLight("states", "idle")->setValue(OST::Idle, false);
    getEltLight("states", "moving")->setValue(OST::Busy, false);
    getEltLight("states", "shooting")->setValue(OST::Idle, false);
    getEltLight("states", "solving")->setValue(OST::Idle, false);
    getEltLight("states", "compute")->setValue(OST::Idle, true);

    logInfo("SMRequestMove");

    double oldRA, newRA;

    /* get mount RA */
    if (!getModNumber(getString("devices", "mount"), "EQUATORIAL_EOD_COORD", "RA", oldRA))
    {
        logInfo("SMRequestMove error 1");
        emit Abort();
        return;
    }

    if (_mountPointingWest)
    {
        newRA = oldRA - 0.5; // 1h = 15°
        if (newRA < 0) newRA = newRA + 24;
    }
    else
    {
        newRA = oldRA + 0.5;
        if (newRA >= 24) newRA = newRA - 24;
    }

    _slewing = false;  // wait for IPS_BUSY before accepting IPS_OK as move done
    logInfo("SMRequestMove oldRA=%1 newRA=%2", {oldRA, newRA});
    if (!sendModNewNumber(getString("devices", "mount"), "EQUATORIAL_EOD_COORD", "RA", newRA))
    {
        logInfo("SMRequestMove error 2");
        emit Abort();
        return;
    }
    emit RequestMoveDone();

}
void Polar::SMCompute()
{
    logInfo("SMCompute");
    getEltLight("states", "idle")->setValue(OST::Idle, false);
    getEltLight("states", "moving")->setValue(OST::Idle, false);
    getEltLight("states", "shooting")->setValue(OST::Idle, false);
    getEltLight("states", "solving")->setValue(OST::Idle, false);
    getEltLight("states", "compute")->setValue(OST::Busy, true);

    INDI::IEquatorialCoordinates coord2000, coordNow;
    coordNow.rightascension = _solver.solution.ra * 24 / 360;
    coordNow.declination = _solver.solution.dec;

    //coord2000.rightascension=_solver.solution.ra;
    //coord2000.declination=_solver.solution.dec;

    OST::ImgData dta = _image->ImgStats();
    dta.starsCount = _solver.stars.size();
    dta.solverRA = _solver.solution.ra;
    dta.solverDE = _solver.solution.dec;
    dta.solverOrientation = _solver.solution.orientation;
    // Issue #296 - mirror flag, independent of orientation above.
    dta.solverFlipped = (_solver.solution.parity == FITSImage::NEGATIVE);
    dta.isSolved = true;
    getEltImg("image", "image")->setValue(dta, true);

    if (_itt == 0)
    {
        //INDI::ObservedToJ2000(&coordNow,_t0,&coord2000);
        //_ra0=coord2000.rightascension;
        //_de0=coord2000.declination;
        _ra0 = _solver.solution.ra;
        _de0 = _solver.solution.dec;
        logInfo("ra0=%1", {QString::number(_ra0)});
        logInfo("de0=%1", {QString::number(_de0)});

    }
    if (_itt == 1)
    {
        //INDI::ObservedToJ2000(&coordNow,_t1,&coord2000);
        //_ra1=coord2000.rightascension;
        //_de1=coord2000.declination;
        _ra1 = _solver.solution.ra;
        _de1 = _solver.solution.dec;
        logInfo("ra1=%1", {QString::number(_ra1)});
        logInfo("de1=%1", {QString::number(_de1)});
    }
    if (_itt == 2)
    {
        //INDI::ObservedToJ2000(&coordNow,_t2,&coord2000);
        //_ra2=coord2000.rightascension;
        //_de2=coord2000.declination;
        _ra2 = _solver.solution.ra;
        _de2 = _solver.solution.dec;
        logInfo("ra2=%1", {QString::number(_ra2)});
        logInfo("de2=%1", {QString::number(_de2)});
    }

    getEltFloat("values", "ra0")->setValue(_ra0, false);
    getEltFloat("values", "de0")->setValue(_de0, false);
    getEltFloat("values", "t0")->setValue(_t0, false);
    getEltFloat("values", "ra1")->setValue(_ra1, false);
    getEltFloat("values", "de1")->setValue(_de1, false);
    getEltFloat("values", "t1")->setValue(_t1, false);
    getEltFloat("values", "ra2")->setValue(_ra2, false);
    getEltFloat("values", "de2")->setValue(_de2, false);
    getEltFloat("values", "t2")->setValue(_t2, true);

    _itt++;
    if (_itt < 3) emit ComputeDone();
    else
    {
        // Tell the mount where it actually is now that the 3-point
        // measurement is done - its own pointing model otherwise stays
        // exactly as inaccurate as it was before this alignment run,
        // since nothing else in this procedure ever syncs it. _ra2/_de2
        // is this last (3rd) capture's own solve, the mount's current
        // actual position.
        syncMount(_ra2, _de2);
        emit PolarDone();
    }

}
void Polar::syncMount(double ra_j2000_deg, double dec_j2000_deg)
{
    QString mount = getString("devices", "mount");
    INDI::BaseDevice dp = getDevice(mount.toStdString().c_str());
    if (!dp.isValid())
    {
        logWarning("syncMount: mount device not found");
        return;
    }
    if (!sendModNewSwitch(mount, "ON_COORD_SET", "SYNC", ISS_ON))
    {
        logWarning("syncMount: failed to switch to SYNC mode");
        return;
    }
    INDI::PropertyNumber prop = dp.getNumber("EQUATORIAL_EOD_COORD");
    if (!prop.isValid())
    {
        logWarning("syncMount: EQUATORIAL_EOD_COORD not found");
        sendModNewSwitch(mount, "ON_COORD_SET", "SLEW", ISS_ON);
        return;
    }
    INDI::IEquatorialCoordinates j2000pos, observed;
    j2000pos.rightascension = ra_j2000_deg / 15.0;  // degrees -> hours
    j2000pos.declination    = dec_j2000_deg;
    double jd = ln_get_julian_from_sys();
    INDI::J2000toObserved(&j2000pos, jd, &observed);
    prop.findWidgetByName("RA")->value  = observed.rightascension;
    prop.findWidgetByName("DEC")->value = observed.declination;
    sendNewNumber(prop);
    if (!sendModNewSwitch(mount, "ON_COORD_SET", "SLEW", ISS_ON))
        logWarning("syncMount: failed to restore SLEW mode");
    logInfo("Mount synced: RA=%1h DEC=%2°", {QString::number(observed.rightascension), QString::number(observed.declination)});
}
QPointF Polar::solverToAzAlt(double ra_j2000_deg, double dec_j2000_deg, double jd)
{
    // Use J2000 RA/Dec directly (no precession correction).
    // Applying J2000→apparent precession introduces differential DEC errors between
    // the three images (because the DEC precession rate varies strongly with RA),
    // which distorts the arc and produces large spurious azimuth errors.
    // Ekos/KStars uses the same J2000-direct approach.
    double ra_h  = ra_j2000_deg * 24.0 / 360.0;   // degrees -> hours
    double dec_d = dec_j2000_deg;                  // degrees

    // Hour angle (LST - RA_J2000)
    double gst = ln_get_apparent_sidereal_time(jd);       // hours, Greenwich
    double lst = gst + _observerLon / 15.0;               // hours, local (East positive)
    double ha  = lst - ra_h;                              // hours
    while (ha >  12.0) ha -= 24.0;
    while (ha < -12.0) ha += 24.0;

    // Equatorial -> horizontal (standard trigonometric formula)
    // Convention: Az = 0 North, 90 East, 180 South, 270 West
    double lat_r = _observerLat * M_PI / 180.0;
    double ha_r  = ha * 15.0   * M_PI / 180.0;   // hours -> degrees -> radians
    double dec_r = dec_d       * M_PI / 180.0;

    double sin_alt = sin(lat_r) * sin(dec_r) + cos(lat_r) * cos(dec_r) * cos(ha_r);
    sin_alt = qBound(-1.0, sin_alt, 1.0);
    double alt_rad = asin(sin_alt);

    double cos_az_num = sin(dec_r) - sin(alt_rad) * sin(lat_r);
    double cos_az_den = cos(alt_rad) * cos(lat_r);
    double az_rad;
    if (fabs(cos_az_den) < 1e-10)
    {
        az_rad = 0.0;  // zenith or nadir, azimuth undefined
    }
    else
    {
        double cos_az = qBound(-1.0, cos_az_num / cos_az_den, 1.0);
        az_rad = acos(cos_az);
        if (sin(ha_r) > 0.0) az_rad = 2.0 * M_PI - az_rad;  // quadrant correction
    }

    return QPointF(az_rad * 180.0 / M_PI, alt_rad * 180.0 / M_PI);
}

void Polar::SMComputeFinal()
{
    logInfo("SMComputeFinal");
    //_ra0=354.1265137671062;  _de0=0.2921369570805727;_t0=1643110224331;
    //_ra1=339.12724652172227; _de1=0.300002845425132; _t1=1643110229671;
    //_ra2=324.1279546867718;  _de2=0.315854040156525; _t2=1643110234681;
    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal RA 0 = " <<     _ra0;
    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal DE 0 = " <<     _de0;
    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal t 0  = " <<     _t0;

    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal RA 1 = " <<     _ra1;
    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal DE 1 = " <<     _de1;
    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal t 1  = " <<     _t1;

    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal RA 2 = " <<     _ra2;
    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal DE 2 = " <<     _de2;
    //BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal t 2  = " <<     _t2;
    /*double dra1=360*(_t1-_t0)/(1000*3600*24);
    double dra2=360*(_t2-_t0)/(1000*3600*24);

    BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal DRA1-0 = " << dra1;
    BOOST_LOG_TRIVIAL(debug) << "SMComputeFinal DRA2-0 = " << dra2;*/

    // Convert each J2000 solution to Az/Alt using observer position and capture time
    double jd0 = 2440587.5 + _t0 / (86400.0 * 1000.0);
    double jd1 = 2440587.5 + _t1 / (86400.0 * 1000.0);
    double jd2 = 2440587.5 + _t2 / (86400.0 * 1000.0);

    QPointF azAlt0 = solverToAzAlt(_ra0, _de0, jd0);
    QPointF azAlt1 = solverToAzAlt(_ra1, _de1, jd1);
    QPointF azAlt2 = solverToAzAlt(_ra2, _de2, jd2);
    logInfo("azAlt0: az=%1 alt=%2", {QString::number(azAlt0.x()), QString::number(azAlt0.y())});
    logInfo("azAlt1: az=%1 alt=%2", {QString::number(azAlt1.x()), QString::number(azAlt1.y())});
    logInfo("azAlt2: az=%1 alt=%2", {QString::number(azAlt2.x()), QString::number(azAlt2.y())});

    Rotations::V3 p0(Rotations::azAlt2xyz(azAlt0));
    Rotations::V3 p1(Rotations::azAlt2xyz(azAlt1));
    Rotations::V3 p2(Rotations::azAlt2xyz(azAlt2));
    Rotations::V3 axis = Rotations::getAxis(p0, p1, p2);

    if (axis.length() < 0.9)
    {
        // It failed to normalize the vector, something's wrong.
        logWarning("Normal vector too short. findAxis failed.");
        emit Abort();
        return;
    }

    // Make sure we're pointing to the correct pole (north or south)
    bool northernHemisphere = (_observerLat >= 0.0);
    if ((northernHemisphere && axis.x() < 0) || (!northernHemisphere && axis.x() > 0))
    {
        axis = Rotations::V3(-axis.x(), -axis.y(), -axis.z());
    }

    QPointF azAlt = Rotations::xyz2azAlt(axis);
    logInfo("axis azAlt: az=%1 alt=%2", {QString::number(azAlt.x()), QString::number(azAlt.y())});

    // Azimuth error: how far the axis is from due North (should be 0)
    _erraz = azAlt.x();
    // Altitude error: difference between actual axis altitude and observer latitude
    _erralt = azAlt.y() - _observerLat;
    _errtot = sqrt(square(_erraz) + square(_erralt));
    //BOOST_LOG_TRIVIAL(debug) << "azimuthCenter "  << _erraz;
    //BOOST_LOG_TRIVIAL(debug) << "altitudeCenter " << _erralt;
    //BOOST_LOG_TRIVIAL(debug) << "PA error °"       << _errtot;
    getEltFloat("errors", "erraz")->setValue(_erraz, false);
    getEltFloat("errors", "erralt")->setValue(_erralt, false);
    getEltFloat("errors", "errtot")->setValue(_errtot, false);
    getEltFloat("errors", "errazmn")->setValue(_erraz * 60, false);
    getEltFloat("errors", "erraltmn")->setValue(_erralt * 60, false);
    getEltFloat("errors", "errtotmn")->setValue(_errtot * 60, true);

    // Store the Az/Alt of image 3 as the reference for the correction loop
    _refAz  = azAlt2.x();
    _refAlt = azAlt2.y();
    logInfo("Correction reference: refAz=%1 refAlt=%2", {QString::number(_refAz), QString::number(_refAlt)});

    // Draw initial error overlay on the last image and publish it
    if (!_lastRawImage.isNull())
    {
        QImage overlaid = _lastRawImage.copy();
        drawErrorOverlay(overlaid, _erraz, _erralt, _errtot,
                         _solver.solution.orientation);
        atomicSaveJpeg(overlaid, getWebroot() + "/" + getModuleName() + ".jpeg", 90);
        OST::ImgData dta = _image->ImgStats();
        dta.mUrlJpeg = getModuleName() + ".jpeg";
        dta.solverOrientation = _solver.solution.orientation;
        // Issue #296 - mirror flag, independent of orientation above.
        dta.solverFlipped = (_solver.solution.parity == FITSImage::NEGATIVE);
        dta.isSolved = true;
        getEltImg("image", "image")->setValue(dta, true);
    }

    getEltLight("states", "idle")->setValue(OST::Idle, false);
    getEltLight("states", "moving")->setValue(OST::Idle, false);
    getEltLight("states", "shooting")->setValue(OST::Idle, false);
    getEltLight("states", "solving")->setValue(OST::Idle, false);
    getEltLight("states", "compute")->setValue(OST::Busy, true);

    emit ComputeFinalDone();
    return;

}

void Polar::SMCorrCompute()
{
    logInfo("SMCorrCompute");
    getEltLight("states", "compute")->setValue(OST::Busy, true);

    // Current J2000 position from solver
    double currentRA  = _solver.solution.ra;   // J2000 degrees
    double currentDEC = _solver.solution.dec;  // J2000 degrees

    // Convert to Az/Alt using the same epoch as the reference image (_t2),
    // so sidereal rotation cancels out and the Az/Alt delta is purely mechanical.
    double jdRef = 2440587.5 + _t2 / (86400.0 * 1000.0);
    QPointF currentAzAlt = solverToAzAlt(currentRA, currentDEC, jdRef);

    // Displacement in Az/Alt from the calibration reference image
    // When the user adjusts the mount, this displacement tracks the correction applied
    double dAz  = currentAzAlt.x() - _refAz;
    double dAlt = currentAzAlt.y() - _refAlt;

    // Remaining error = initial error minus the correction already applied
    double remainAz  = _erraz  - dAz;
    double remainAlt = _erralt - dAlt;
    double remainTot = sqrt(remainAz * remainAz + remainAlt * remainAlt);

    logInfo("Correction loop: dAz=%1 dAlt=%2 remainAz=%3 remainAlt=%4", {QString::number(dAz), QString::number(dAlt), QString::number(remainAz), QString::number(remainAlt)});

    getEltFloat("errors", "erraz")->setValue(remainAz, false);
    getEltFloat("errors", "erralt")->setValue(remainAlt, false);
    getEltFloat("errors", "errtot")->setValue(remainTot, false);
    getEltFloat("errors", "errazmn")->setValue(remainAz * 60, false);
    getEltFloat("errors", "erraltmn")->setValue(remainAlt * 60, false);
    getEltFloat("errors", "errtotmn")->setValue(remainTot * 60, true);

    // Draw overlay with remaining error on the latest image
    if (!_lastRawImage.isNull())
    {
        QImage overlaid = _lastRawImage.copy();
        drawErrorOverlay(overlaid, remainAz, remainAlt, remainTot,
                         _solver.solution.orientation);
        atomicSaveJpeg(overlaid, getWebroot() + "/" + getModuleName() + ".jpeg", 90);
        OST::ImgData dta = _image->ImgStats();
        dta.mUrlJpeg = getModuleName() + ".jpeg";
        dta.solverOrientation = _solver.solution.orientation;
        // Issue #296 - mirror flag, independent of orientation above.
        dta.solverFlipped = (_solver.solution.parity == FITSImage::NEGATIVE);
        dta.isSolved = true;
        getEltImg("image", "image")->setValue(dta, true);
    }

    emit CorrComputeDone();
}

void Polar::drawErrorOverlay(QImage &img, double erraz, double erralt, double errtot, double orientation)
{
    if (img.isNull()) return;

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing);

    int cx = img.width()  / 2;
    int cy = img.height() / 2;

    // Scale so the total error spans 30% of image height; minimum 50 px/degree
    double totalDeg = qMax(fabs(errtot), 0.01);
    double maxPx    = img.height() * 0.30;
    double scale    = qMax(maxPx / totalDeg, 50.0);  // pixels per degree

    // Rotate the drawing frame so that "up" aligns with celestial North in the image.
    // orientation (degrees) is the angle from North to the image's up direction.
    painter.translate(cx, cy);
    painter.rotate(-orientation);

    // Triangle vertices in the rotated frame (origin = image center, up = North):
    // P1 = current polar axis position
    // P2 = P1 + altitude correction (toward North)
    // P3 = P2 + azimuth correction (toward East) = target (pole)
    QPoint p1(0, 0);
    QPoint p2(0,                       -qRound(erralt * scale));
    QPoint p3(qRound(erraz  * scale),  -qRound(erralt * scale));

    painter.setPen(QPen(QColor(255, 220, 0), 2));
    painter.drawLine(p1, p2);
    painter.setPen(QPen(QColor(0, 230, 0), 2));
    painter.drawLine(p2, p3);
    painter.setPen(QPen(QColor(230, 0, 0), 2));
    painter.drawLine(p1, p3);

    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawEllipse(p1, 4, 4);
    painter.setBrush(QColor(255, 220, 0));
    painter.drawEllipse(p2, 4, 4);
    painter.setBrush(QColor(0, 230, 0));
    painter.drawEllipse(p3, 4, 4);

    // Labels: reset transform to keep text readable, map rotated points back to screen coords.
    double th = orientation * M_PI / 180.0;
    double cosT = cos(th), sinT = sin(th);
    auto toScreen = [&](QPoint p) -> QPointF
    {
        return QPointF(cx + p.x() * cosT + p.y() * sinT,
                       cy - p.x() * sinT + p.y() * cosT);
    };

    painter.resetTransform();
    QFont font = painter.font();
    font.setPixelSize(14);
    font.setBold(true);
    painter.setFont(font);

    painter.setPen(QColor(255, 220, 0));
    painter.drawText(toScreen(p2) + QPointF(8, 0), QString("ALT %1'").arg(erralt * 60.0, 0, 'f', 1));
    painter.setPen(QColor(0, 230, 0));
    painter.drawText(toScreen(p3) + QPointF(8, 0), QString("AZ %1'").arg(erraz * 60.0, 0, 'f', 1));
    painter.setPen(QColor(230, 0, 0));
    painter.drawText((toScreen(p1) + toScreen(p3)) / 2.0 + QPointF(8, -6),
                     QString("TOT %1'").arg(errtot * 60.0, 0, 'f', 1));

    painter.end();
}

void Polar::SMFindStars()
{

    getEltLight("states", "idle")->setValue(OST::Idle, false);
    getEltLight("states", "moving")->setValue(OST::Idle, false);
    getEltLight("states", "shooting")->setValue(OST::Idle, false);
    getEltLight("states", "solving")->setValue(OST::Busy, false);
    getEltLight("states", "compute")->setValue(OST::Idle, true);

    logInfo("SMFindStars");

    /* get mount DEC */
    if (!getModNumber(getString("devices", "mount"), "EQUATORIAL_EOD_COORD", "DEC", _mountDEC))
    {
        emit Abort();
        return;
    }

    /* get mount RA */
    if (!getModNumber(getString("devices", "mount"), "EQUATORIAL_EOD_COORD", "RA", _mountRA))
    {
        emit Abort();
        return;
    }

    _solver.stars.clear();

    connect(this, &IndiModule::fieldSolved,      this, &Polar::OnSucessSolve, Qt::UniqueConnection);
    connect(this, &IndiModule::fieldSolveFailed, this, &Polar::OnFailSolve,   Qt::UniqueConnection);

    bool started = solveField([this]()
    {
        // Convert mount hint from EOD (EQUATORIAL_EOD_COORD) to J2000 — solver expects J2000
        INDI::IEquatorialCoordinates mountEod, mountJ2000;
        mountEod.rightascension = _mountRA;
        mountEod.declination    = _mountDEC;
        double jdHint = 2440587.5 + QDateTime::currentMSecsSinceEpoch() / (86400.0 * 1000.0);
        INDI::ObservedToJ2000(&mountEod, jdHint, &mountJ2000);

        SolveFieldRequest req;
        req.indexFolders << "/usr/share/astrometry";
        req.usePosition = true;
        req.searchRaDeg = mountJ2000.rightascension * 360.0 / 24.0;
        req.searchDecDeg = mountJ2000.declination;

        int profile = qBound(0, getInt("parameters", "sepprofile"), 7);
        SSolver::Parameters params = StellarSolver::getBuiltInProfiles()[profile];
        double fovWidthDeg = _ccdX * _ccdSampling / 3600.0;  // actual horizontal FOV, not diagonal
        params.minwidth = 0.5 * fovWidthDeg;
        params.maxwidth = 1.1 * fovWidthDeg;
        params.search_radius = 3;
        req.params = params;
        return req;
    });
    if (!started)
    {
        disconnect(this, &IndiModule::fieldSolved,      this, &Polar::OnSucessSolve);
        disconnect(this, &IndiModule::fieldSolveFailed, this, &Polar::OnFailSolve);
        emit Abort();
    }
}
void Polar::OnSucessSolve()
{
    disconnect(this, &IndiModule::fieldSolved,      this, &Polar::OnSucessSolve);
    disconnect(this, &IndiModule::fieldSolveFailed, this, &Polar::OnFailSolve);

    logInfo("SEP finished");
    OST::ImgData dta = mAnalysisImage->ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    dta.starsCount = _solver.stars.size();
    dta.solverRA = _solver.solution.ra;
    dta.solverDE = _solver.solution.dec;
    dta.solverOrientation = _solver.solution.orientation;
    // Issue #296 - mirror flag, independent of orientation above.
    dta.solverFlipped = (_solver.solution.parity == FITSImage::NEGATIVE);
    dta.isSolved = true;
    getEltImg("image", "image")->setValue(dta, true);

    emit FindStarsDone();
}
void Polar::OnFailSolve()
{
    disconnect(this, &IndiModule::fieldSolved,      this, &Polar::OnSucessSolve);
    disconnect(this, &IndiModule::fieldSolveFailed, this, &Polar::OnFailSolve);
    logWarning("Solver failed to find a solution");
    emit FindStarsFailed();
}
void Polar::OnSolverLog(QString &text)
{
    //logDebug(text);
}
void Polar::SMAbort()
{
    emit AbortDone();
    _machine.stop();
    getEltLight("states", "idle")->setValue(OST::Idle, false);
    getEltLight("states", "moving")->setValue(OST::Idle, false);
    getEltLight("states", "shooting")->setValue(OST::Idle, false);
    getEltLight("states", "solving")->setValue(OST::Idle, false);
    getEltLight("states", "compute")->setValue(OST::Idle, true);

}
