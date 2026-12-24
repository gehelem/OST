#include "inspector.h"
#include <solverprofiles.h>
#include <QFileInfo>
#include <QPainter>
#include <imagequality.h>
#include <opencv2/opencv.hpp>
// OpenCV 5.0 (confirmed: Arch's current opencv package) moved
// contourArea()/boundingRect() out of imgproc entirely, into a brand
// new "geometry" module (opencv2/geometry/2d.hpp) - that module does
// not exist at all on OpenCV 4.x (Ubuntu's version), hence the version
// guard rather than just including both unconditionally.
#if CV_VERSION_MAJOR >= 5
#include <opencv2/geometry.hpp>
#else
#include <opencv2/imgproc.hpp>
#endif
#include <algorithm>
#include <cmath>
#include "version.cc"

// Robust circle fit (Kasa's algebraic method) through a set of boundary
// points. Unlike a filled-area centroid/moments, this tolerates a partial
// arc -- it still recovers something close to the true center when the ring
// is reduced to a crescent (badly decollimated donut whose shadow eats into
// the outer boundary, breaking the usual "hole inside a ring" topology).
static bool fitCircleKasa(const std::vector<cv::Point> &pts, cv::Point2d &center)
{
    int const n = static_cast<int>(pts.size());
    if (n < 8)
        return false;

    cv::Mat A(n, 3, CV_64F);
    cv::Mat b(n, 1, CV_64F);
    for (int i = 0; i < n; i++)
    {
        double x = pts[i].x;
        double y = pts[i].y;
        A.at<double>(i, 0) = 2.0 * x;
        A.at<double>(i, 1) = 2.0 * y;
        A.at<double>(i, 2) = 1.0;
        b.at<double>(i, 0) = x * x + y * y;
    }
    cv::Mat sol;
    if (!cv::solve(A, b, sol, cv::DECOMP_SVD))
        return false;

    center.x = sol.at<double>(0, 0);
    center.y = sol.at<double>(1, 0);
    return true;
}

Inspector *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Inspector *basemodule = new Inspector(name, label, profile, availableModuleLibs);
    return basemodule;
}

Inspector::Inspector(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)

{
    loadOstPropertiesFromFile(":inspector.json");
    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Image inspector and collimation assistant module");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("template", "inspector");

    giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
    giveMeCameraControls();
    giveMeAFocuser();
    giveMeAFilterWheel();

    giveMeAnActions();
    defineMeAsImager();

    OST::PropertyMulti *pm = getProperty("actions");
    pm->setRule(OST::SwitchsRule::AtMostOne);

    // Capture drivers.
    OST::ElementBool *b = new OST::ElementBool("shoot", "Shoot", "10", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("photo_camera");
    pm->addElt(b);

    b = new OST::ElementBool("loop", "Loop", "20", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("loop");
    pm->addElt(b);

    b = new OST::ElementBool("stop", "Stop", "30", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("stop");
    pm->addElt(b);

    b = new OST::ElementBool("reload", "Reload", "40", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    pm->addElt(b);

    // The non-exclusive "inspector" / "collimator" analysis selectors live in
    // their own persistent "analysistype" property (see inspector.json), not here.

    // Focuser helpers -- manual defocus for the collimation workflow. A
    // separate property (issue #300): these buttons are driven independently
    // from the capture ones above (a focuser move can run while a capture
    // loop is active, and vice versa), so they can't share one AtMostOne
    // group with them - same level1 ("Actions") keeps them in the same
    // frontend panel regardless.
    giveMeAnActionsGroup("focuseractions", "Focuser", "0001");
    OST::PropertyMulti *pmFocuser = getProperty("focuseractions");
    pmFocuser->setRule(OST::SwitchsRule::AtMostOne);

    b = new OST::ElementBool("sethome", "Set home", "10", "");
    b->setDirectEdit(true);
    pmFocuser->addElt(b);

    b = new OST::ElementBool("gohome", "Go home", "20", "");
    b->setDirectEdit(true);
    pmFocuser->addElt(b);

    b = new OST::ElementBool("gointra", "Go intra", "30", "");
    b->setDirectEdit(true);
    pmFocuser->addElt(b);

    b = new OST::ElementBool("goextra", "Go extra", "40", "");
    b->setDirectEdit(true);
    pmFocuser->addElt(b);

    // "analysis" (HFR corner diagram display, OnSucessSEP()'s SEP/star
    // path) and "collimanalysis" (analyzeFrame()'s OpenCV donut pipeline)
    // used to be dumped together into "parms" - split since neither has
    // anything to do with the other's own analysis path.
    if (!getStore().contains("analysis"))
    {
        OST::PropertyMulti* pmAnalysis = new OST::PropertyMulti("analysis", "Analysis display", OST::ReadWrite,
                "Parameters", "", "Parameters300", true, false);
        createProperty(pmAnalysis);
    }
    if (!getStore().contains("collimanalysis"))
    {
        OST::PropertyMulti* pmCollim = new OST::PropertyMulti("collimanalysis", "Collimation analysis",
                OST::ReadWrite, "Parameters", "", "Parameters400", true, false);
        createProperty(pmCollim);
    }

    auto *i = new OST::ElementInt("cornersize", "Corner size (pixels)", "50", "");
    i->setAutoUpdate(true);
    i->setDirectEdit(true);
    i->setMinMax(0, 2000, false);
    i->setValue(200);
    i->setSlider(OST::SliderAndValue, false);
    getProperty("analysis")->addElt(i);

    // Collimation-analysis safety bounds (Gilles, 2026-10-04: a flat/
    // featureless frame -- overexposed, underexposed, or just no donut in
    // frame -- makes the OpenCV contour pipeline in analyzeFrame() both
    // very slow and prone to drawing incoherent contours across the whole
    // image; a saturated frame in particular can threshold into one giant
    // blob, whose "local refinement" step then runs an expensive Otsu
    // threshold + contour search over a near-full-frame ROI -- see
    // analyzeFrame()'s own comments on each bound for the full story).
    auto *f = new OST::ElementFloat("mindynrange", "Min. std dev to analyze (ADU)", "52", "");
    f->setAutoUpdate(true);
    f->setDirectEdit(true);
    f->setMinMax(0, 1000, false);
    f->setValue(20);
    f->setSlider(OST::SliderAndValue, false);
    getProperty("collimanalysis")->addElt(f);

    f = new OST::ElementFloat("maxstarsize", "Max candidate size (% of frame)", "54", "");
    f->setAutoUpdate(true);
    f->setDirectEdit(true);
    f->setMinMax(0.1, 50, false);
    f->setValue(5);
    f->setSlider(OST::SliderAndValue, false);
    getProperty("collimanalysis")->addElt(f);

    // Coarse-detection sensitivity (Gilles, 2026-10-04, on a real noisy
    // frame where several real donuts weren't detected at all: "je suis un
    // peu decu de la detection des donuts" -- the coarse adaptiveThreshold()
    // in analyzeFrame() is the gatekeeper; anything it misses never reaches
    // the per-candidate local-refinement step that could otherwise recover
    // it). Exposed as tunables (defaults match the previous hardcoded
    // behavior exactly: margin=5, blockdivisor=8) rather than guessed new
    // constants, since the right values depend on the actual camera/gain/
    // noise floor and can only really be found by testing against real
    // frames -- not something buildable/testable from here.
    f = new OST::ElementFloat("threshmargin", "Detection sensitivity margin (0-255, lower = more sensitive)", "56",
                              "");
    f->setAutoUpdate(true);
    f->setDirectEdit(true);
    f->setMinMax(0, 50, false);
    f->setValue(5);
    f->setSlider(OST::SliderAndValue, false);
    getProperty("collimanalysis")->addElt(f);

    auto *bd = new OST::ElementInt("blockdivisor", "Detection locality (frame size / N, higher = more local)", "58",
                                   "");
    bd->setAutoUpdate(true);
    bd->setDirectEdit(true);
    bd->setMinMax(2, 64, false);
    bd->setValue(8);
    bd->setSlider(OST::SliderAndValue, false);
    getProperty("collimanalysis")->addElt(bd);

    // Reject point-like candidates (frame not actually defocused enough for
    // the donut method -- see analyzeFrame()'s own comment on this) below
    // this equivalent radius, in pixels -- Gilles, 2026-10-04, after a
    // wild convergence line turned out to come from a near-focus star
    // field, not real donuts.
    auto *msr = new OST::ElementInt("minstarradius", "Min. candidate radius (pixels)", "60", "");
    msr->setAutoUpdate(true);
    msr->setDirectEdit(true);
    msr->setMinMax(0, 200, false);
    msr->setValue(5);
    msr->setSlider(OST::SliderAndValue, false);
    getProperty("collimanalysis")->addElt(msr);

    // HFR map corner diagram: 4-point (rectangle) layout matches a
    // 4-screw collimation scheme, 3-point (triangle) matches the more
    // common 3-screw one at 120 degrees apart.
    auto *layout = new OST::ElementInt("hfrlayout", "HFR corner diagram layout", "62", "");
    layout->lovAdd(0, "Rectangle (4 points)");
    layout->lovAdd(1, "Triangle (3 points)");
    layout->setLovConstrained(true);
    layout->setValue(0, false);
    layout->setAutoUpdate(true);
    layout->setDirectEdit(true);
    getProperty("analysis")->addElt(layout);

    // Triangle orientation, degrees. Capped to 0-120 rather than 0-360:
    // the diagram has 3-fold symmetry, so anything beyond 120 degrees
    // just repeats an orientation already reachable within that range.
    auto *triAngle = new OST::ElementFloat("triangleangle", "Triangle orientation (deg)", "64", "");
    triAngle->setAutoUpdate(true);
    triAngle->setDirectEdit(true);
    triAngle->setMinMax(0, 120, false);
    triAngle->setValue(0);
    triAngle->setSlider(OST::SliderAndValue, false);
    getProperty("analysis")->addElt(triAngle);

    getEltLight("states", "idle")->setValue(OST::Ok, true);
    getEltLight("focushome", "defined")->setValue(OST::Idle, true);

    // Was unconditional here, ignoring "startup" entirely - now decided by
    // IndiModule::onAfterInit() (indiatstart/devatstart/confsatstart),
    // called after the constructor finishes anyway (Controller::loadModule()/
    // ModuleWorker::start()).

    connect(this, &Inspector::newImage, this, &Inspector::OnNewImage);
    // Issue #277: IndiModule::findStars() owns _solver's connect/disconnect
    // internally and re-emits this once its asynchronous SEP extraction
    // settles - connected once here instead of per-call like before.
    connect(this, &IndiModule::starsFound, this, &Inspector::OnSucessSEP);
}

Inspector::~Inspector()
{

}

bool Inspector::hasFocuser(void)
{
    return !getString("devices", "focuser").isEmpty();
}


void Inspector::onExternalEvent(OST::ExtEvent event)
{
    //qDebug() << "Inspector::onExternalEventBase event = " << OST::ExtEvToString(event.ev) << " p=" << event.prpkey << " e=" <<
    //         event.eltkey << " l=" << event.lovkey << " i=" << event.line;

    // onExternalEventBase already applied the incoming SV value before this
    // runs - getBool() below reads exactly what this click just set, so a
    // toggle-off click (same key, false) doesn't re-run the action below
    // (setValue()'s return only reflects min/max validity, never false for
    // a plain bool, so a key match alone used to be enough to fire these).
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "actions")
    {
        if (event.eltkey == "shoot" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                mState = "single";
                getEltLight("states", "idle")->setValue(OST::Idle, false);
                setStateEvent(OST::Busy, "shooting", "shoot", "single shot started");
                initIndi();
                Shoot();
            }
        }
        if (event.eltkey == "loop" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                mState = "loop";
                getEltLight("states", "idle")->setValue(OST::Idle, false);
                setStateEvent(OST::Busy, "shooting", "loop", "loop shooting started");
                initIndi();
                Shoot();
            }
        }
        if (event.eltkey == "reload" && getBool(event.prpkey, event.eltkey))
        {
            if (getEltBool(event.prpkey, event.eltkey)->setValue(true, true))
            {
                getEltBool("actions", "reload")->setValue(false, true);
                getProperty(event.prpkey)->setState(OST::Ok, true);
            }
        }
        if (event.eltkey == "stop" && getBool(event.prpkey, event.eltkey))
        {
            // "stop" is guaranteed true->false here (the guard above
            // requires it currently true), but notify both anyway - a
            // future 3rd element here shouldn't depend on which one
            // happens to be the one guaranteed to change.
            getEltBool("actions", "loop")->setValue(false, true);
            getEltBool("actions", "stop")->setValue(false, true);
            emit Abort();
            mState = "idle";
            getEltLight("states", "shooting")->setValue(OST::Idle, false);
            getEltLight("states", "analyzing")->setValue(OST::Idle, false);
            getEltLight("states", "idle")->setValue(OST::Ok, true);
            getProperty("actions")->setState(OST::Ok, true);
            setStateEvent(OST::Ok, "idle", "stop", "inspector stopped");
            // Going idle for a while, not between loop iterations - kill
            // the solver child process now rather than leave it resident
            // (see IndiModule::releaseSolver()).
            releaseSolver();
        }
    }

    if (event.ev == OST::ExtEvType::SV && event.prpkey == "focuseractions")
    {
        if (event.eltkey == "sethome" && getBool(event.prpkey, event.eltkey))
        {
            getEltBool(event.prpkey, event.eltkey)->setValue(true, true);
            setHome();
            getEltBool(event.prpkey, event.eltkey)->setValue(false, true);
        }
        // Focuser move buttons: press now, and either release immediately (no
        // command sent) or keep pressed until ABS_FOCUS_POSITION settles, which
        // onUpdateProperty() watches for.
        if ((event.eltkey == "gohome" || event.eltkey == "gointra" || event.eltkey == "goextra")
                && getBool(event.prpkey, event.eltkey))
        {
            getEltBool(event.prpkey, event.eltkey)->setValue(true, true);
            bool sent = false;
            if (event.eltkey == "gohome")
                sent = goHome();
            else if (event.eltkey == "gointra")
                sent = goIntra();
            else
                sent = goExtra();

            if (sent)
                mFocuserButton = event.eltkey;
            else
                getEltBool(event.prpkey, event.eltkey)->setValue(false, true);
        }
    }

    if (event.ev == OST::ExtEvType::J2 && event.prpkey == "fileselect" && event.eltkey == "name")
    {
        // "name" only ever carries the webroot-relative part (same convention
        // as the "files" list, see controller.en.md#fichiers) - the physical
        // path is rebuilt here, canonicalized and checked back against the
        // webroot so a stray "../" in a manually-typed value can't escape it.
        QString relPath = getString("fileselect", "name");
        QString fullPath = getWebroot() + (relPath.startsWith("/") ? relPath : "/" + relPath);
        QString canonicalWebroot = QFileInfo(getWebroot()).canonicalFilePath();
        QString canonicalRequested = QFileInfo(fullPath).canonicalFilePath();
        bool withinWebroot = !canonicalRequested.isEmpty()
                              && (canonicalRequested == canonicalWebroot || canonicalRequested.startsWith(canonicalWebroot + "/"));
        logDebug(" file = %1", {fullPath});
        bool ok = withinWebroot && loadImageFromFits(canonicalRequested, [this]()
        {
            mState = "single";
        });
        if (ok)
        {
            getProperty("actions")->setState(OST::Ok, true);
            emit newImage();
        }
        else
        {
            getProperty("actions")->setState(OST::Error, true);
            logDebug(" failed to load %1", {fullPath});
        }
    }
}

void Inspector::onUpdateProperty(INDI::Property property)
{
    // Focuser move tracking. Watch ONLY ABS_FOCUS_POSITION: while the focuser
    // is moving it stays BUSY, then goes back to OK (or ALERT on failure).
    // Release the pressed gohome/gointra/goextra button on that transition.
    // Done before the mState guard: the focuser buttons work while idle.
    if (QString(property.getDeviceName()) == getString("devices", "focuser")
            && QString(property.getName()) == "ABS_FOCUS_POSITION")
    {
        IPState st = property.getState();
        if (st == IPS_OK || st == IPS_ALERT)
        {
            // Issue #294 - mFocuserButton is also written from
            // onExternalEvent()'s gohome/gointra/goextra handling (main
            // thread); check-and-clear it together with the writes it
            // gates, deferred as one step onto the main thread instead of
            // reading/writing it directly from here.
            invokeOnMainThread([this, st]()
            {
                if (mFocuserButton.isEmpty())
                    return;
                getEltBool("focuseractions", mFocuserButton)->setValue(false, true);
                getProperty("focuseractions")->setState(st == IPS_OK ? OST::Ok : OST::Error, true);
                mFocuserButton.clear();
            });
        }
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
        // Issue #294 - mState is also written from onExternalEvent()/
        // finishSingle()/Shoot() (main thread); check it as one step
        // there instead of reading it directly from this (INDI) thread.
        invokeOnMainThread([this]()
        {
            if (mState == "idle")
                return;
            logWarning("cameraAlert");
            emit cameraAlert();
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
            if (mState == "idle")
                return;
            //logInfo("FrameResetDone");
            emit FrameResetDone();
        });
    }
}

void Inspector::newBLOB(INDI::PropertyBlob pblob)
{
    if (QString(pblob.getDeviceName()) != getString("devices", "camera"))
        return;

    // Issue #294 - mState is also written from onExternalEvent()/
    // finishSingle()/Shoot() (main thread); read it and flip the actions
    // property's state as one step there instead of touching them
    // directly from this (INDI) thread, same reasoning as focus.cpp/
    // sequencer.cpp/navigator.cpp/guider.cpp/dofassistant.cpp's own
    // newBLOB() guards. The heavy decode below still runs on this thread.
    bool running = invokeOnMainThreadBlocking<bool>([this]()
    {
        bool r = (mState != "idle");
        if (r)
            getProperty("actions")->setState(OST::Ok, true);
        return r;
    });
    if (!running)
        return;

    loadImageFromBlob(pblob, 64);
    emit newImage();
}

void Inspector::initIndi(void)
{
    connectIndi();
    connectDevice(getString("devices", "camera"));
    if (hasFocuser())
        connectDevice(getString("devices", "focuser"));
    setBLOBMode(B_ALSO, getString("devices", "camera").toStdString().c_str(), nullptr);
    if (getString("devices", "camera") == "CCD Simulator")
    {
        //sendModNewNumber(getString("devices", "camera"), "SIMULATOR_SETTINGS", "SIM_TIME_FACTOR", 0.01 );
    }
    enableDirectBlobAccess(getString("devices", "camera").toStdString().c_str(), nullptr);
}

void Inspector::Shoot(void)
{
    if (!setFocalLengthAndDiameter())
    {
        getProperty("actions")->setState(OST::Error, true);
        finishSingle(false);
        return;
    }
    if (!requestCapture(getString("devices", "camera"), getFloat("parms", "exposure"), getInt("parms", "gain"),
                        getInt("parms", "offset")))
    {
        getProperty("actions")->setState(OST::Error, true);
        finishSingle(false);
        return;
    }
    getEltLight("states", "shooting")->setValue(OST::Busy, true);
    getProperty("actions")->setState(OST::Busy, true);
}

void Inspector::finishSingle(bool success)
{
    getEltBool("actions", "shoot")->setValue(false, true);
    getEltBool("actions", "stop")->setValue(false, true);
    getEltBool("actions", "loop")->setValue(false, true);
    getEltBool("actions", "reload")->setValue(false, true);
    getEltLight("states", "shooting")->setValue(OST::Idle, false);
    getEltLight("states", "analyzing")->setValue(OST::Idle, false);
    if (success)
    {
        getEltLight("states", "idle")->setValue(OST::Ok, true);
        getProperty("actions")->setState(OST::Ok, true);
        setStateEvent(OST::Ok, "ready", "shootdone", "shot finished");
    }
    mState = "idle";
    // Single shot, not a loop - kill the solver child process now rather
    // than leave it resident until the next shot (see
    // IndiModule::releaseSolver()).
    releaseSolver();
}

void Inspector::refreshPreview()
{
    // A local snapshot, not _image itself: newBLOB()'s own
    // loadImageFromBlob() can reassign _image to the next frame at any
    // time from the module's INDI client thread - confirmed live,
    // crashed on an empty histogram read from a frame this function had
    // already moved past _image's own replacement.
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
    getEltImg("image", "image")->setValue(dta, true);
}

void Inspector::blankImage(const QString &prop)
{
    getEltImg(prop, "image")->setValue(OST::ImgData(), true);
}

void Inspector::OnNewImage()
{
    bool const doInspect = getBool("analysistype", "inspector");
    bool const doCollim  = getBool("analysistype", "collimator");
    bool const doSharp   = getBool("analysistype", "sharpness");

    // A selection change mid-loop must not leave a stale map on screen next to
    // a fresh one built from a different source frame: as soon as an analysis
    // is switched off, blank its result images.
    if (mPrevInspect && !doInspect)
    {
        blankImage("hfr");
        blankImage("shape");
        blankImage("corners");
    }
    if (mPrevCollim && !doCollim)
        blankImage("collim");
    mPrevInspect = doInspect;
    mPrevCollim = doCollim;

    getEltLight("states", "shooting")->setValue(OST::Idle, false);
    getEltLight("states", "analyzing")->setValue(OST::Busy, true);

    if (doSharp)
        computeSharpness();

    if (doCollim)
        analyzeFrame();

    if (doInspect)
    {
        // Blank before starting rather than after a bad outcome: a failed
        // or star-less run must not leave the previous frame's maps on
        // screen looking like a result for this one.
        blankImage("hfr");
        blankImage("shape");
        blankImage("corners");
        // Asynchronous: StellarSolver emits successSEP -> OnSucessSEP(), which
        // publishes the maps and then continues the loop / ends the single shot.
        runInspection();
        return;
    }

    getEltLight("states", "analyzing")->setValue(OST::Idle, true);

    if (!doCollim)
        refreshPreview();

    if (mState == "loop")
        Shoot();
    else
        finishSingle();
}

void Inspector::runInspection(void)
{
    // IndiModule::findStars() takes its own currentImage() snapshot (into
    // mAnalysisImage, read back below) and owns _solver's connect/
    // disconnect - starsFound() fires OnSucessSEP() once StellarSolver's
    // own asynchronous extraction settles.
    findStars([this]()
    {
        // "1-Default" has no minarea/initialKeep cap, so a nebula-heavy
        // frame's background texture can extract tens of thousands of
        // spurious sources and blow the findstars timeout computing
        // HFR/ellipse for each one - "sepprofile" lets this be picked
        // per setup instead of hardcoding one profile for every image.
        int profile = qBound(0, getInt("parameters", "sepprofile"), 7);
        return builtInSolverProfiles()[profile];
    }, qBound(1, getInt("parameters", "zoning"), 64));
}

void Inspector::OnSucessSEP()
{
    //qDebug() << "OnSucessSEP";

    getProperty("actions")->setState(OST::Ok, true);

    QSharedPointer<fileio> img = mAnalysisImage;

    //image->saveMapToJpeg(_webroot+"/"+_modulename+".jpeg",100,_solver.stars);
    QList<fileio::Record> rec = img->getRecords();
    QImage rawImage = img->getRawQImage();
    QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
    im.setColorTable(rawImage.colorTable());
    QImage imHFR = rawImage.convertToFormat(QImage::Format_ARGB32);
    //imHFR.setColorTable(rawImage.colorTable());
    QImage imShape = rawImage.convertToFormat(QImage::Format_RGB32);
    imShape.setColorTable(rawImage.colorTable());
    int imgWidth = img->getStats().width;
    int imgHeight = img->getStats().height;

    double ech = getSampling();

    // A solver run that fails or hasn't produced its first result yet
    // leaves HFRZones at its default of 1 and HFRavgZone empty - skip the
    // zone maps this cycle instead of indexing into those empty arrays.
    bool haveZoneData = _solver.HFRZones >= 2
                         && _solver.HFRavgZone.size() == _solver.HFRZones * _solver.HFRZones;

    /****************************************************************** HFR */
    /****************************************************************** HFR */
    /****************************************************************** HFR */
    /****************************************************************** HFR */

    QPainter p2;
    if (haveZoneData)
    {
        /* smoothing avg 8 surround cell */
        QList<float> smoothedHFR = _solver.HFRavgZone;
        for (int line = 1; line < _solver.HFRZones - 1 ; line++)
        {
            for (int column = 1; column < _solver.HFRZones - 1; column++)
            {
                int i = _solver.HFRZones * line + column;
                smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column - 1];
                smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column - 0];
                smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column + 1];
                smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column - 1];
                smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column + 1];
                smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column - 1];
                smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column - 0];
                smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column + 1];
                smoothedHFR[i] = smoothedHFR[i] / 9;
            }
        }
        /* first row */
        for (int column = 1; column < _solver.HFRZones - 1; column++)
        {
            int line = 0;
            int i = _solver.HFRZones * line + column;
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column - 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] / 6;
        }
        /* last row */
        for (int column = 1; column < _solver.HFRZones - 1; column++)
        {
            int line = _solver.HFRZones - 1;
            int i = _solver.HFRZones * line + column;
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column - 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] / 6;
        }
        /* first column */
        for (int line = 1; line < _solver.HFRZones - 1 ; line++)
        {
            int column = 0;
            int i = _solver.HFRZones * line + column;
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column - 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column - 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] / 6;
        }
        /* last column */
        for (int line = 1; line < _solver.HFRZones - 1 ; line++)
        {
            int column = _solver.HFRZones - 1;
            int i = _solver.HFRZones * line + column;
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column - 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column - 0];
            smoothedHFR[i] = smoothedHFR[i] / 6;
        }
        /*corners*/
        {
            /* upper left */
            int line = 0;
            int column = 0;
            int i = _solver.HFRZones * line + column;
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column + 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] / 4;
            /* upper right */
            line = 0;
            column = _solver.HFRZones - 1;
            i = _solver.HFRZones * line + column;
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 0) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column + 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 1) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] / 4;
            /* lower left */
            line = _solver.HFRZones - 1;
            column = 0;
            i = _solver.HFRZones * line + column;
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column + 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 0) + column + 1];
            smoothedHFR[i] = smoothedHFR[i] / 4;
            /* lower right */
            line = _solver.HFRZones - 1;
            column = _solver.HFRZones - 1;
            i = _solver.HFRZones * line + column;
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column + 0];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line - 1) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] + _solver.HFRavgZone[_solver.HFRZones * (line + 0) + column - 1];
            smoothedHFR[i] = smoothedHFR[i] / 4;
        }
        /* calculate min & max HFR */
        float minHFR = 99;
        float maxHFR = 0;
        for (int i = 0; i < _solver.HFRZones * _solver.HFRZones ; i++)
        {
            if (smoothedHFR[i] < minHFR) minHFR = smoothedHFR[i];
            if ((smoothedHFR[i] > maxHFR) && (smoothedHFR[i] < 99)) maxHFR = smoothedHFR[i];
        }
        /*zoning*/
        p2.begin(&imHFR);
        p2.setOpacity(0.5);
        for (int line = 0; line < _solver.HFRZones ; line++)
        {
            for (int column = 0; column < _solver.HFRZones; column++)
            {
                int zone = _solver.HFRZones * line + column;

                int x = (imgWidth / _solver.HFRZones) * (column) ;
                int y = (imgHeight / _solver.HFRZones) * (line) ;
                int dx = imgWidth / _solver.HFRZones;
                int dy = imgHeight / _solver.HFRZones;

                qreal alpha = 1 * (smoothedHFR[zone] - minHFR) / (maxHFR - minHFR);
                unsigned int r = 255 * (smoothedHFR[zone] - minHFR) / (maxHFR - minHFR);
                unsigned int g = 255 * (maxHFR - smoothedHFR[zone]) / (maxHFR - minHFR);
                p2.fillRect(QRect(x / 2, y / 2, dx / 2, dy / 2), qRgb(r, 0, 0));


            }
        }
        p2.end();
    }

    /*surround stars*/
    p2.begin(&imHFR);
    p2.setPen(QPen(Qt::blue, 10));
    for( FITSImage::Star s : _solver.stars )
    {
        int x = s.x;
        int y = s.y;
        int hfr = s.HFR;
        p2.drawEllipse(QPoint(x / 2, y / 2), hfr, hfr);
    }
    p2.end();




    /* HFR corner diagram - rectangle (4-point) or triangle (3-point, see
       "hfrlayout"/"triangleangle" in "analysis") */
    QPainter p;
    p.begin(&imHFR);
    p.setPen(QPen(Qt::white));
    p.setFont(QFont("Courrier", im.width() / 50, QFont::Normal));
    int mul = 200;

    if (getInt("analysis", "hfrlayout") == 1)
    {
        // Triangle: each star is bucketed by its angle from the frame
        // center into one of 3 sectors 120 degrees apart, the first one
        // centered on "triangleangle" - same running-average-per-bucket
        // approach as the rectangle's 4 quadrants below, just with 3
        // angular buckets instead of 4 positional ones.
        double cx = im.width() / 2.0;
        double cy = im.height() / 2.0;
        double orientation = getFloat("analysis", "triangleangle");
        double sectorHFR[3] = {0, 0, 0};
        int sectorCount[3] = {0, 0, 0};
        for (FITSImage::Star s : _solver.stars)
        {
            double angle = std::atan2(s.y - cy, s.x - cx) * 180.0 / 3.14159;
            // Shifted so the bucket boundaries fall at orientation+60,
            // +180, +300 - i.e. each bucket is centered on its own
            // orientation+120*k rather than starting there.
            double shifted = fmod(angle - orientation + 60 + 720, 360);
            int sector = static_cast<int>(shifted / 120);
            sectorHFR[sector] = (sectorCount[sector] * sectorHFR[sector] + s.HFR * ech) / (sectorCount[sector] + 1);
            sectorCount[sector]++;
        }

        double radius = im.height() / 3.0;
        QVector<QPointF> triPoints;
        QVector<QPointF> textPos;
        for (int k = 0; k < 3; k++)
        {
            double a = (orientation + 120 * k) * 3.14159 / 180.0;
            double r = radius + mul * (sectorHFR[k] - _solver.HFRavg * ech);
            triPoints << QPointF(cx + r * cos(a), cy + r * sin(a));
            textPos << QPointF(cx + radius * cos(a), cy + radius * sin(a));
        }
        p.drawPolygon(triPoints);
        p.drawText(QRect(0, 0, im.width(), im.height()), Qt::AlignCenter, QString::number(_solver.HFRavg * ech, 'f',
                   3) + "''");
        for (int k = 0; k < 3; k++)
            p.drawText(textPos[k], QString::number(sectorHFR[k], 'f', 3) + "''");
    }
    else
    {
        int upperLeftI = 0;
        int lowerLeftI = 0;
        int upperRightI = 0;
        int lowerRightI = 0;
        upperLeftHFR = 0;
        lowerLeftHFR = 0;
        upperRightHFR = 0;
        lowerRightHFR = 0;
        for( FITSImage::Star s : _solver.stars )
        {
            if ( (s.x < (im.width() / 2)) && (s.y < (im.height() / 2) ))
            {
                upperLeftHFR = ( upperLeftI * upperLeftHFR + s.HFR * ech) / (upperLeftI + 1);
                upperLeftI++;
            }
            if ( (s.x > (im.width() / 2)) && (s.y < (im.height() / 2) ))
            {
                upperRightHFR = (upperRightI * upperRightHFR + s.HFR * ech ) / (upperRightI + 1);
                upperRightI++;
            }
            if ( (s.x < (im.width() / 2)) && (s.y > (im.height() / 2) ))
            {
                lowerLeftHFR = (lowerLeftI * lowerLeftHFR + s.HFR * ech) / (lowerLeftI + 1);
                lowerLeftI++;
            }
            if ( (s.x > (im.width() / 2)) && (s.y > (im.height() / 2) ))
            {
                lowerRightHFR = (lowerRightI * lowerRightHFR + s.HFR * ech) / (lowerRightI + 1);
                lowerRightI++;
            }
        };

        QVector<QPointF> hexPoints;
        hexPoints << QPointF(1 * im.width() / 4 - mul * (upperLeftHFR - _solver.HFRavg * ech),
                             1 * im.height() / 4 - mul * (upperLeftHFR - _solver.HFRavg * ech));
        hexPoints << QPointF(3 * im.width() / 4 + mul * (upperRightHFR - _solver.HFRavg * ech),
                             1 * im.height() / 4 - mul * (upperRightHFR - _solver.HFRavg * ech));
        hexPoints << QPointF(3 * im.width() / 4 - mul * (lowerRightHFR - _solver.HFRavg * ech),
                             3 * im.height() / 4 + mul * (lowerRightHFR - _solver.HFRavg * ech));
        hexPoints << QPointF(1 * im.width() / 4 + mul * (lowerLeftHFR - _solver.HFRavg * ech),
                             3 * im.height() / 4 + mul * (lowerLeftHFR - _solver.HFRavg * ech));
        p.drawPolygon(hexPoints);
        p.drawText(  QRect(0, 0, im.width(), im.height()), Qt::AlignCenter, QString::number(_solver.HFRavg * ech, 'f', 3) + "''");
        p.drawText(1 * im.width() / 4, 1 * im.height() / 4, QString::number(upperLeftHFR, 'f', 3) + "''");
        p.drawText(3 * im.width() / 4, 1 * im.height() / 4, QString::number(upperRightHFR, 'f', 3) + "''");
        p.drawText(1 * im.width() / 4, 3 * im.height() / 4, QString::number(lowerLeftHFR, 'f', 3) + "''");
        p.drawText(3 * im.width() / 4, 3 * im.height() / 4, QString::number(lowerRightHFR, 'f', 3) + "''");
    }

    p.end();

    atomicSaveJpeg(imHFR, getWebroot() + "/" + getModuleName() + "HFR.jpeg");

    /****************************************************************** corners */
    /****************************************************************** corners */
    /****************************************************************** corners */
    /****************************************************************** corners */

    int h = rawImage.height();
    int w = rawImage.width();
    int sw = getInt("analysis", "cornersize");
    int sh = sw * h / w;

    //QImage corners = QImage(3 * s, 3 * s, QImage::Format_RGB32);
    QImage corners = QImage(sw * 3, sh * 3, QImage::Format_RGB32);
    corners.setColorTable(rawImage.colorTable());
    corners.fill(Qt::green);
    QPainter painter(&corners);

    // drawImage(target, image,source)
    painter.drawImage(QRect(0 * sw, 0 * sh, sw, sh), rawImage, QRect(0, 0, sw, sh));               //upper left
    painter.drawImage(QRect(1 * sw, 0 * sh, sw, sh), rawImage, QRect(w / 2 - sw / 2, 0, sw, sh));  //upper middle
    painter.drawImage(QRect(2 * sw, 0 * sh, sw, sh), rawImage, QRect(w - sw, 0, sw, sh));          //upper right

    painter.drawImage(QRect(0 * sw, 1 * sh, sw, sh), rawImage, QRect(0, h / 2 - sw / 2, sw, sh)); //middle left
    painter.drawImage(QRect(1 * sw, 1 * sh, sw, sh), rawImage, QRect(w / 2 - sw / 2, h / 2 - sh / 2, sw, sh)); //middle middle
    painter.drawImage(QRect(2 * sw, 1 * sh, sw, sh), rawImage, QRect(w - sw, h / 2 - sh / 2, sw, sh)); //middle right

    painter.drawImage(QRect(0 * sw, 2 * sh, sw, sh), rawImage, QRect(0, h - sh, sw, sh)); //lower left
    painter.drawImage(QRect(1 * sw, 2 * sh, sw, sh), rawImage, QRect(w / 2 - sw / 2, h - sh, sw, sh)); //lower middle
    painter.drawImage(QRect(2 * sw, 2 * sh, sw, sh), rawImage, QRect(w - sw, h - sh, sw, sh)); //lower right

    painter.setPen(QPen(Qt::red));
    painter.drawRect(QRect(sw, 0, sw, 3 * sh - 1));
    painter.drawRect(QRect(0, sh, 3 * sw - 1, sh));
    painter.drawRect(QRect(0, 0, 3 * sw - 1, 3 * sh - 1));

    painter.end();
    atomicSaveJpeg(corners, getWebroot() + "/" + getModuleName() + "corners.jpeg");
    atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg");

    /****************************************************************** aberations */
    /****************************************************************** aberations */
    /****************************************************************** aberations */
    /****************************************************************** aberations */

    int ellipseSize = 0.20 * imgHeight / _solver.HFRZones;

    if (haveZoneData)
    {
        /* min and max aberations */
        float eMin = 99;
        float eMax = 0;
        for (int line = 0; line < _solver.HFRZones ; line++)
        {
            for (int column = 0; column < _solver.HFRZones; column++)
            {
                int zone = _solver.HFRZones * line + column;
                float e = _solver.aAxeAvgZone[zone] / _solver.bAxeAvgZone[zone] - 1;
                if (e < eMin) eMin = e;
                if (e > eMax) eMax = e;
            }
        }

        /* draw aberations */
        p2.begin(&imShape);
        p2.setOpacity(0.5);
        p2.setPen(QPen(Qt::red, 10));
        for (int line = 0; line < _solver.HFRZones ; line++)
        {
            for (int column = 0; column < _solver.HFRZones; column++)
            {
                int zone = _solver.HFRZones * line + column;

                int x = (imgWidth / _solver.HFRZones) * (column + 0.5) ;
                int y = (imgHeight / _solver.HFRZones) * (line + 0.5) ;
                float e = _solver.aAxeAvgZone[zone] / _solver.bAxeAvgZone[zone] - 1;
                float dx = (0.5 * imgWidth / _solver.HFRZones) * ((e - eMin) / (eMax - eMin)) * cos(_solver.thetaAvgZone[zone] * 3.14159 /
                           360);
                float dy = (0.5 * imgWidth / _solver.HFRZones) * ((e - eMin) / (eMax - eMin)) * sin(_solver.thetaAvgZone[zone] * 3.14159 /
                           360);

                p2.drawLine(x / 2 - dx, y / 2 - dy, x / 2 + dx, y / 2 + dy);
            }
        }
        p2.end();
    }
    atomicSaveJpeg(imShape, getWebroot() + "/" + getModuleName() + "shape.jpeg");


    OST::ImgData dta = img->ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    dta.HFRavg = ech * _solver.HFRavg;
    dta.starsCount = _solver.stars.size();
    getEltImg("image", "image")->setValue(dta, true);

    dta = img->ImgStats();
    dta.mUrlJpeg = getModuleName() + "corners.jpeg";
    getEltImg("corners", "image")->setValue(dta, true);
    dta.mUrlJpeg = getModuleName() + "HFR.jpeg";
    getEltImg("hfr", "image")->setValue(dta, true);
    dta.mUrlJpeg = getModuleName() + "shape.jpeg";
    getEltImg("shape", "image")->setValue(dta, true);



    emit FindStarsDone();

    getEltLight("states", "analyzing")->setValue(OST::Idle, true);

    if (mState == "loop")
        Shoot();
    else
        finishSingle();
}

// -------------------------------------------------------------------------
// Collimation analysis (defocused donuts, OpenCV). cf. collimator-spec.md.
// -------------------------------------------------------------------------
void Inspector::analyzeFrame(void)
{
    // A local snapshot, not _image itself: newBLOB()'s own
    // loadImageFromBlob() runs on the module's INDI client thread and can
    // reassign _image to the next frame at any time (confirmed live:
    // crashed reading a histogram never computed for a frame this
    // function had already moved past).
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    FITSImage::Statistic stats = img->getStats();
    uint8_t *buffer = img->getImageBuffer();
    if (!buffer || stats.width == 0 || stats.height == 0)
        return;

    // A frame with (almost) no local contrast -- flat sky, fully
    // saturated, or essentially black -- has nothing for the contour
    // pipeline below to usefully find, and running it anyway is both slow
    // and prone to drawing incoherent contours across the whole frame (see
    // the "coarse candidate detection" comment further down for why) --
    // Gilles, 2026-10-04: "si l'image est plate ... l'analyse opencv est
    // tres tres longue, et me dessine des contours incoherents sur toute
    // l'image". Bail out the same way the <2-donuts case below does,
    // before doing any OpenCV work at all.
    if (stats.stddev[0] < getFloat("collimanalysis", "mindynrange"))
    {
        getProperty("stars")->clearGrid();
        getProperty("stars")->emitAll();
        getEltLight("correction", "quality")->setValue(OST::Error, true);

        double const scale = getSampling();
        QImage rawImage = img->getRawQImage();
        QImage overlay = rawImage.convertToFormat(QImage::Format_RGB32);
        overlay.setColorTable(rawImage.colorTable());
        double const sx = overlay.width() > 0 ? overlay.width() / static_cast<double>(stats.width) : 1.0;
        double const sy = overlay.height() > 0 ? overlay.height() / static_cast<double>(stats.height) : 1.0;
        QPainter painter(&overlay);
        painter.setRenderHint(QPainter::Antialiasing);
        drawConvergenceOverlay(painter, stats.width / 2.0, stats.height / 2.0, 0, 0, false,
                               std::isfinite(scale) && scale > 0 ? scale : 0, sx, sy);
        painter.end();
        publishCollimationImages(img, overlay);
        return;
    }

    // Wrap the raw buffer as an OpenCV Mat. v1 assumes a mono camera (the
    // usual case for collimation/guide cameras) -- color/Bayer is not
    // handled here.
    cv::Mat raw;
    if (stats.bytesPerPixel == 2)
        raw = cv::Mat(stats.height, stats.width, CV_16UC1, buffer);
    else
        raw = cv::Mat(stats.height, stats.width, CV_8UC1, buffer);

    // Stretch to 8-bit for thresholding/contour work.
    double lo = stats.min[0];
    double hi = stats.max[0];
    if (hi <= lo)
        hi = lo + 1;
    cv::Mat img8;
    raw.convertTo(img8, CV_8UC1, 255.0 / (hi - lo), -255.0 * lo / (hi - lo));

    // Coarse candidate detection. A single global Otsu threshold picks one
    // brightness level for the whole frame, so a field with donuts of very
    // different brightness loses the faint ones under the bright one's
    // threshold. Adaptive threshold compares each pixel to its own local
    // neighborhood instead, so it catches both. Morphological close/open
    // bridges small gaps in a ring's edge and removes speckle noise before
    // contour extraction.
    //
    // Both knobs below are tunable ("threshmargin"/"blockdivisor" on
    // "collimanalysis") -- this is the step that actually decides whether a faint
    // donut gets picked up at all; anything it misses never reaches the
    // per-candidate local-refinement step further down. Gilles, 2026-10-04,
    // on a real frame where several visible donuts weren't detected: "je
    // suis un peu decu de la detection des donuts".
    int const blockDivisor = getInt("collimanalysis", "blockdivisor");
    int const blockSize = std::max(21, (std::min(stats.width, stats.height) / blockDivisor) | 1); // odd
    cv::Mat coarseBin;
    cv::adaptiveThreshold(img8, coarseBin, 255, cv::ADAPTIVE_THRESH_GAUSSIAN_C, cv::THRESH_BINARY, blockSize,
                          -getFloat("collimanalysis", "threshmargin"));
    cv::Mat const morphKernel = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3));
    cv::morphologyEx(coarseBin, coarseBin, cv::MORPH_CLOSE, morphKernel);
    cv::morphologyEx(coarseBin, coarseBin, cv::MORPH_OPEN, morphKernel);

    std::vector<std::vector<cv::Point>> rawCandidates;
    cv::findContours(coarseBin, rawCandidates, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    getProperty("stars")->clearGrid();

    double const minArea = 30.0; // reject noise speckles
    // Upper bound too -- a real donut is always a small fraction of the
    // frame. Without this, a saturated/overexposed frame (near-uniform
    // bright value) can threshold into one giant blob covering almost the
    // whole image; the "local refinement" step below then runs an
    // expensive Otsu threshold + contour search + per-pixel centroid loop
    // over a near-full-frame ROI -- the main source of both "tres tres
    // longue" and the crash on small configs (a correspondingly huge
    // cv::Mat::zeros allocation) -- Gilles, 2026-10-04: "limite la
    // recherche des contours sur une surface raisonnable".
    double const maxArea = getFloat("collimanalysis", "maxstarsize") / 100.0 * stats.width * stats.height;
    double const cx0 = stats.width / 2.0;
    double const cy0 = stats.height / 2.0;

    // A real donut, meaningfully defocused, has a sizeable apparent radius;
    // a plain point-like star (frame not actually defocused, or barely so)
    // thresholds into a tiny blob that still clears minArea but carries no
    // real ring-deformation signal -- its "deformation vector" further down
    // is then pure centroid noise. Left in, a field of such points (cf.
    // Gilles, 2026-10-04, showing the raw frame behind an earlier wild
    // convergence-line screenshot: real point stars, not donuts) poisons
    // the convergence fit with noise instead of being correctly recognized
    // as "not enough donuts to analyze" (the existing starPos.size() < 2
    // case). Reject anything whose equivalent radius (from its coarse
    // area) is below a tunable floor before it's even considered a
    // candidate.
    double const minRadiusPx = getInt("collimanalysis", "minstarradius");

    // Also bound how many candidates actually reach the expensive local-
    // refinement step below: a frame that's just noisy (not flat enough to
    // trip the stddev bail-out above, but with no real donuts) can still
    // produce hundreds of small contours that individually pass
    // minArea/maxArea/minRadiusPx. A real collimation frame realistically
    // has a handful of donuts, so keep only the largest ones.
    std::vector<std::vector<cv::Point>> candidates;
    for (const std::vector<cv::Point> &c : rawCandidates)
    {
        double const area = cv::contourArea(c);
        if (area < minArea || area > maxArea)
            continue;
        if (minRadiusPx > 0 && std::sqrt(area / CV_PI) < minRadiusPx)
            continue;
        candidates.push_back(c);
    }
    int const maxCandidates = 60;
    if (static_cast<int>(candidates.size()) > maxCandidates)
    {
        std::sort(candidates.begin(), candidates.end(),
                  [](const std::vector<cv::Point> &a, const std::vector<cv::Point> &b)
        {
            return cv::contourArea(a) > cv::contourArea(b);
        });
        candidates.resize(maxCandidates);
    }

    // Pixels -> arcsec, same convention as the rest of OST (getSampling()).
    double scale = getSampling();
    if (!std::isfinite(scale) || scale <= 0)
        scale = 0;

    QImage rawImage = img->getRawQImage();
    QImage overlay = rawImage.convertToFormat(QImage::Format_RGB32);
    overlay.setColorTable(rawImage.colorTable());
    QPainter painter(&overlay);
    painter.setRenderHint(QPainter::Antialiasing);

    // The display image (via fileio::generateQImage()) may be downsampled
    // relative to the full-resolution analysis buffer -- scale every drawn
    // coordinate down to match, while keeping all the reported property values
    // (stars grid, correction, convergence point) in true full-resolution px.
    double const overlaySx = overlay.width() > 0 ? overlay.width() / static_cast<double>(stats.width) : 1.0;
    double const overlaySy = overlay.height() > 0 ? overlay.height() / static_cast<double>(stats.height) : 1.0;

    std::vector<cv::Point2d> starPos;  // donut center, absolute image px
    std::vector<cv::Point2d> deform;   // deformation vector, px

    for (const std::vector<cv::Point> &candidate : candidates)
    {
        // candidates is already filtered to [minArea, maxArea] above.

        // Local refinement: re-threshold (Otsu) just this candidate's own
        // neighborhood, expanded a bit around its coarse bounding box. This
        // gives each star its own brightness-appropriate binary mask instead
        // of inheriting a one-size-fits-all threshold, and RETR_CCOMP on that
        // local patch recovers the outer/hole contour pair cleanly.
        cv::Rect coarseBox = cv::boundingRect(candidate);
        int const marginX = coarseBox.width / 4 + 4;
        int const marginY = coarseBox.height / 4 + 4;
        cv::Rect box(coarseBox.x - marginX, coarseBox.y - marginY,
                     coarseBox.width + 2 * marginX, coarseBox.height + 2 * marginY);
        box &= cv::Rect(0, 0, img8.cols, img8.rows);
        if (box.width <= 0 || box.height <= 0)
            continue;

        cv::Mat roi = img8(box);
        cv::Mat localBin;
        cv::threshold(roi, localBin, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);

        std::vector<std::vector<cv::Point>> localContours;
        std::vector<cv::Vec4i> localHierarchy;
        cv::findContours(localBin, localContours, localHierarchy, cv::RETR_CCOMP, cv::CHAIN_APPROX_SIMPLE);

        int bestIdx = -1;
        double bestArea = 0;
        for (size_t j = 0; j < localContours.size(); j++)
        {
            if (localHierarchy[j][3] != -1)
                continue; // top-level only
            double a = cv::contourArea(localContours[j]);
            if (a > bestArea)
            {
                bestArea = a;
                bestIdx = static_cast<int>(j);
            }
        }
        if (bestIdx < 0 || bestArea < minArea)
            continue;

        // Circle fit through the outer boundary rather than its filled-area
        // centroid: tolerates a partial arc, so it still recovers something
        // close to the star's true position even when the shadow has eaten
        // into the outer boundary (crescent case, no separate child/hole
        // contour) -- see fitCircleKasa() above.
        std::vector<cv::Point> outerFull = localContours[bestIdx];
        for (cv::Point &pt : outerFull)
            pt += box.tl();

        cv::Point2d center;
        if (!fitCircleKasa(outerFull, center))
            continue;

        // Ring mask: filled outer contour minus every hole found inside it,
        // in the local ROI's own coordinate space.
        cv::Mat mask = cv::Mat::zeros(box.size(), CV_8UC1);
        cv::drawContours(mask, localContours, bestIdx, cv::Scalar(255), cv::FILLED);
        for (int child = localHierarchy[bestIdx][2]; child != -1; child = localHierarchy[child][0])
            cv::drawContours(mask, localContours, child, cv::Scalar(0), cv::FILLED);

        // Deformation vector: intensity-weighted centroid of the ring alone
        // (excluding the shadow, when one was detected) versus the fitted
        // circle center above. This stays meaningful both for a strongly
        // comatic/"V"-shaped ring and for a crescent (shadow eating into the
        // boundary), unlike comparing two fitted ellipse centers.
        double sumI = 0, sumX = 0, sumY = 0;
        for (int y = 0; y < mask.rows; y++)
        {
            const uchar *mrow = mask.ptr<uchar>(y);
            const uchar *irow = roi.ptr<uchar>(y);
            for (int x = 0; x < mask.cols; x++)
            {
                if (mrow[x])
                {
                    double v = irow[x];
                    sumI += v;
                    sumX += v * (x + box.x);
                    sumY += v * (y + box.y);
                }
            }
        }
        if (sumI <= 0)
            continue;

        cv::Point2d weighted(sumX / sumI, sumY / sumI);
        cv::Point2d d = weighted - center;

        starPos.push_back(center);
        deform.push_back(d);

        getProperty("stars")->newLine(
        {
            {"x", center.x}, {"y", center.y}, {"dx", d.x}, {"dy", d.y}
        }, true);

        drawStarOverlay(painter, outerFull, center, d, scale, overlaySx, overlaySy);
    }
    getProperty("stars")->emitAll();

    if (starPos.size() < 2)
    {
        getEltLight("correction", "quality")->setValue(OST::Error, true);
        drawConvergenceOverlay(painter, cx0, cy0, 0, 0, false, scale, overlaySx, overlaySy);
        painter.end();
        publishCollimationImages(img, overlay);
        return;
    }

    // Fit D(P) = C - k*P by least squares (P relative to the image center),
    // cf. collimator-spec.md "Principe retenu pour l'algo d'analyse". SVD
    // handles the few-stars / ill-conditioned cases gracefully rather than
    // failing outright.
    int const n = static_cast<int>(starPos.size());
    cv::Mat A(2 * n, 3, CV_64F);
    cv::Mat b(2 * n, 1, CV_64F);
    for (int i = 0; i < n; i++)
    {
        double px = starPos[i].x - cx0;
        double py = starPos[i].y - cy0;
        A.at<double>(2 * i, 0) = 1;
        A.at<double>(2 * i, 1) = 0;
        A.at<double>(2 * i, 2) = -px;
        b.at<double>(2 * i, 0) = deform[i].x;
        A.at<double>(2 * i + 1, 0) = 0;
        A.at<double>(2 * i + 1, 1) = 1;
        A.at<double>(2 * i + 1, 2) = -py;
        b.at<double>(2 * i + 1, 0) = deform[i].y;
    }
    cv::Mat sol;
    cv::solve(A, b, sol, cv::DECOMP_SVD);
    double Cx = sol.at<double>(0, 0);
    double Cy = sol.at<double>(1, 0);
    double k  = sol.at<double>(2, 0);

    double amplitudeArcsec = std::hypot(Cx, Cy) * scale;

    getEltFloat("correction", "cx")->setValue(Cx, false);
    getEltFloat("correction", "cy")->setValue(Cy, false);
    getEltFloat("correction", "amplitude")->setValue(amplitudeArcsec, false);

    bool hasConvergence = std::fabs(k) > 1e-9;
    double convX = cx0;
    double convY = cy0;
    if (hasConvergence)
    {
        convX = cx0 + Cx / k;
        convY = cy0 + Cy / k;

        // Reject a convergence point so far outside the frame it isn't a
        // meaningful answer -- an ill-conditioned fit (k near zero, or
        // deformation vectors dominated by per-star noise rather than a
        // real collimation signal, e.g. stars that aren't actually
        // defocused enough for the donut method to mean anything) can
        // extrapolate arbitrarily far; drawing that literally (a line
        // shooting off past the image edge) is more confusing than useful
        // -- Gilles, 2026-10-04, on exactly this ("et avec cette image ?",
        // the convergence line running clean off the frame).
        double const maxConvDist = 3.0 * std::hypot(stats.width, stats.height);
        if (std::hypot(convX - cx0, convY - cy0) > maxConvDist)
        {
            hasConvergence = false;
            convX = cx0;
            convY = cy0;
        }
    }
    if (hasConvergence)
    {
        getEltFloat("correction", "convergencex")->setValue(convX, false);
        getEltFloat("correction", "convergencey")->setValue(convY, false);
    }

    OST::State quality = OST::Ok;
    if (amplitudeArcsec > 120)
        quality = OST::Error;
    else if (amplitudeArcsec > 30)
        quality = OST::Busy;
    getEltLight("correction", "quality")->setValue(quality, true);

    // Project the collimation vector onto the 3 screws. v1 simplification
    // (cf. collimator-spec.md "Convention mecanique"): fixed 120 deg spacing,
    // no auto-detection of the screws' actual orientation in the image, so
    // screw 1 is arbitrarily "up" (+Y). Correction is -C projected on each
    // screw's axis: dialing in that amount should null the observed error.
    for (int s = 0; s < 3; s++)
    {
        double angle = (M_PI / 2.0) + s * (2.0 * M_PI / 3.0);
        double ux = std::cos(angle);
        double uy = std::sin(angle);
        double proj = -(Cx * ux + Cy * uy) * scale;
        getEltFloat("screws", QString("screw%1").arg(s + 1))->setValue(proj, s == 2);
    }

    drawConvergenceOverlay(painter, cx0, cy0, convX, convY, hasConvergence, scale, overlaySx, overlaySy);
    painter.end();

    publishCollimationImages(img, overlay);
}

// Star-independent focus-quality metric (Laplacian variance, see
// imagequality.h) -- shared with other modules, no local image processing
// here beyond publishing the result.
void Inspector::computeSharpness(void)
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    FITSImage::Statistic localStats = img->getStats();
    uint8_t *buffer = img->getImageBuffer();
    if (!buffer || localStats.width == 0 || localStats.height == 0)
        return;

    double variance = OST::laplacianVarianceSharpness(buffer, localStats.width, localStats.height,
                      localStats.bytesPerPixel, localStats.min[0], localStats.max[0]);
    // Same 100/variance scaling as Focus's own sharpness metric (lower is
    // sharper, consistent with how the rest of OST reads a focus-quality
    // number), not the raw variance.
    getEltFloat("sharpness", "variance")->setValue((variance > 0) ? (100.0 / variance) : 99, true);
}

// The main image must stay virgin (raw frame, no drawing) -- like the
// inspection pipeline, which keeps its overlays in dedicated images. The
// annotated collimation overlay goes to its own "collim" image.
void Inspector::publishCollimationImages(const QSharedPointer<fileio> &img, const QImage &overlay)
{
    if (!img)
        return;

    QImage rawImage = img->getRawQImage();
    QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
    im.setColorTable(rawImage.colorTable());

    atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg");
    atomicSaveJpeg(overlay, getWebroot() + "/" + getModuleName() + "collim.jpeg");

    OST::ImgData dta = img->ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    dta.isSolved = false;
    getEltImg("image", "image")->setValue(dta, true);

    OST::ImgData cdta = img->ImgStats();
    cdta.mUrlJpeg = getModuleName() + "collim.jpeg";
    cdta.isSolved = false;
    getEltImg("collim", "image")->setValue(cdta, true);
}

void Inspector::drawStarOverlay(QPainter &painter, const std::vector<cv::Point> &contour,
                                const cv::Point2d &center, const cv::Point2d &deform, double scale,
                                double sx, double sy)
{
    // All coordinates below are in full-resolution analysis pixels; sx/sy
    // convert them down to the (possibly subsampled) overlay image's own
    // pixel grid -- see the comment in analyzeFrame().
    QPolygon poly;
    for (const cv::Point &p : contour)
        poly << QPoint(qRound(p.x * sx), qRound(p.y * sy));
    painter.setPen(QPen(QColor(80, 160, 255), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolygon(poly);

    // Deformation arrow, exaggerated for visibility -- raw offsets are a few
    // pixels at most, invisible if drawn at true scale.
    double const arrowScale = 8.0;
    QPointF from(center.x * sx, center.y * sy);
    QPointF to((center.x + deform.x * arrowScale) * sx, (center.y + deform.y * arrowScale) * sy);

    double amplitudeArcsec = std::hypot(deform.x, deform.y) * scale;
    QColor color(0, 220, 0);
    if (amplitudeArcsec > 5)
        color = QColor(230, 0, 0);
    else if (amplitudeArcsec > 1)
        color = QColor(255, 160, 0);

    painter.setPen(QPen(color, 2));
    painter.drawLine(from, to);

    double angle = std::atan2(to.y() - from.y(), to.x() - from.x());
    double const headLen = 6.0;
    QPointF h1 = to - QPointF(headLen * std::cos(angle - M_PI / 6.0), headLen * std::sin(angle - M_PI / 6.0));
    QPointF h2 = to - QPointF(headLen * std::cos(angle + M_PI / 6.0), headLen * std::sin(angle + M_PI / 6.0));
    painter.drawLine(to, h1);
    painter.drawLine(to, h2);

    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(from, 3, 3);
}

void Inspector::drawConvergenceOverlay(QPainter &painter, double cx0, double cy0, double convX, double convY,
                                       bool hasConvergence, double scale, double sx, double sy)
{
    QPointF center(cx0 * sx, cy0 * sy);
    double const radiusScale = (sx + sy) / 2.0;

    // Bullseye: tolerance rings at the same amplitude thresholds used for the
    // "quality" light (30"/120").
    painter.setPen(QPen(QColor(255, 255, 255), 1, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    if (scale > 0)
    {
        painter.drawEllipse(center, 30.0 / scale * radiusScale, 30.0 / scale * radiusScale);
        painter.drawEllipse(center, 120.0 / scale * radiusScale, 120.0 / scale * radiusScale);
    }
    painter.setPen(QPen(QColor(255, 255, 255), 1));
    painter.drawLine(center - QPointF(10, 0), center + QPointF(10, 0));
    painter.drawLine(center - QPointF(0, 10), center + QPointF(0, 10));

    if (!hasConvergence)
        return;

    QPointF conv(convX * sx, convY * sy);
    painter.setPen(QPen(QColor(255, 0, 255), 2));
    painter.drawLine(center, conv);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(255, 0, 255));
    painter.drawEllipse(conv, 5, 5);
}

// Record the focuser's current absolute position as the "home" to return to.
// There is deliberately no auto-read at module start: nothing tells us the
// focus is even roughly right, so the user must set it explicitly.
void Inspector::setHome(void)
{
    if (!hasFocuser())
    {
        getProperty("actions")->setState(OST::Error, true);
        return;
    }
    double pos = 0;
    if (!getModNumber(getString("devices", "focuser"), "ABS_FOCUS_POSITION", "FOCUS_ABSOLUTE_POSITION", pos))
    {
        logWarning("setHome - could not read the focuser position");
        getProperty("actions")->setState(OST::Error, true);
        return;
    }
    mHomePosition = pos;
    mHomeDefined = true;
    getEltFloat("focushome", "position")->setValue(pos, true);
    getEltLight("focushome", "defined")->setValue(OST::Ok, true);
    logInfo("setHome - focuser home set to %1", {QString::number(pos)});
    getProperty("actions")->setState(OST::Ok, true);
}

bool Inspector::goHome(void)
{
    if (!hasFocuser())
    {
        getProperty("actions")->setState(OST::Error, true);
        return false;
    }
    if (!mHomeDefined)
    {
        logWarning("goHome - home undefined, use 'Set home' first");
        getProperty("actions")->setState(OST::Ok, true);
        return false;
    }

    QString focuser = getString("devices", "focuser");
    INDI::BaseDevice dp = getDevice(focuser.toStdString().c_str());
    if (!dp.isValid())
    {
        logError("goHome - Unable to find %1 device. Aborting.", {focuser});
        getProperty("actions")->setState(OST::Error, true);
        return false;
    }
    // Native INDI API rather than sendModNewNumber() - that helper only
    // writes the one element it's given, sending every other element of
    // the property out with its last known value instead of what the
    // driver actually expects (see client-messages/device-actions docs'
    // own warning). ABS_FOCUS_POSITION only has one element, so this is
    // mostly for consistency with goIntra()/goExtra() below, where it
    // genuinely matters.
    INDI::PropertyNumber np = dp.getNumber("ABS_FOCUS_POSITION");
    if (!np.isValid())
    {
        logError("goHome - Unable to find %1/ABS_FOCUS_POSITION property. Aborting.", {focuser});
        getProperty("actions")->setState(OST::Error, true);
        return false;
    }
    np[0].setValue(mHomePosition);
    sendNewNumber(np);
    getProperty("actions")->setState(OST::Busy, true);
    return true;
}

bool Inspector::goIntra(void)
{
    return moveFocuser("FOCUS_INWARD");
}

bool Inspector::goExtra(void)
{
    return moveFocuser("FOCUS_OUTWARD");
}

// Shared by goIntra()/goExtra() - direction is "FOCUS_INWARD" or
// "FOCUS_OUTWARD" (the two FOCUS_MOTION switch elements). Native INDI API
// rather than sendModNewSwitch()/sendModNewNumber(): FOCUS_MOTION has two
// elements, and that helper only ever writes the one it's given, sending
// the other out with its last known value - exactly the case its own
// warning calls out (see device-actions.en.md).
bool Inspector::moveFocuser(const char *direction)
{
    if (!hasFocuser())
    {
        getProperty("actions")->setState(OST::Error, true);
        return false;
    }

    QString focuser = getString("devices", "focuser");
    INDI::BaseDevice dp = getDevice(focuser.toStdString().c_str());
    if (!dp.isValid())
    {
        logError("moveFocuser - Unable to find %1 device. Aborting.", {focuser});
        getProperty("actions")->setState(OST::Error, true);
        return false;
    }

    INDI::PropertySwitch sw = dp.getSwitch("FOCUS_MOTION");
    if (!sw.isValid())
    {
        logError("moveFocuser - Unable to find %1/FOCUS_MOTION property. Aborting.", {focuser});
        getProperty("actions")->setState(OST::Error, true);
        return false;
    }
    for (std::size_t i = 0; i < sw.size(); i++)
        sw[i].setState(strcmp(sw[i].getName(), direction) == 0 ? ISS_ON : ISS_OFF);
    sendNewSwitch(sw);

    INDI::PropertyNumber np = dp.getNumber("REL_FOCUS_POSITION");
    if (!np.isValid())
    {
        logError("moveFocuser - Unable to find %1/REL_FOCUS_POSITION property. Aborting.", {focuser});
        getProperty("actions")->setState(OST::Error, true);
        return false;
    }
    np[0].setValue(getInt("focusparams", "offset"));
    sendNewNumber(np);

    getProperty("actions")->setState(OST::Busy, true);
    return true;
}
