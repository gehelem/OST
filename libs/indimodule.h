#ifndef INDIMODULE_h_
#define INDIMODULE_h_
#include <basemodule.h>
#include <baseclient.h>
#include <basedevice.h>
#include <fileio.h>
#include <solverhostprotocol.h>
#include <QJsonObject>
#include <QMutex>
#include <QProcess>
#include <QSharedPointer>
#include <QTimer>
#include <QThread>
#include <functional>



/*!
 * This Class shouldn't be used as is
 * Every functionnal module should inherit it
*/
class IndiModule : public Basemodule, public INDI::BaseClient
{
        Q_OBJECT

    public:
        IndiModule(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~IndiModule() = default;
        void requestProfile(QString profileName);
        void setProfile(QVariantMap profiledata);
        bool connectIndi(void);
        // Implements "startup" (indiatstart/devatstart/confsatstart,
        // libs/indimodule.json), consulted only once, right after this
        // module is instantiated (onAfterInit()/OnStartupConnectDevices()
        // below) - never reconsidered on a later reconnect, deliberately
        // separate from serveractions/devicesactions (same underlying
        // connectIndi()/connectAllDevices()/loadDevicesConfs(), but
        // callable any time from the UI, with no link back to these
        // startup flags).
        // A concrete module overriding onAfterInit() itself (Allsky,
        // Parkmanager) MUST call IndiModule::onAfterInit() from its own
        // override, or this is skipped entirely for it.
        void onAfterInit(void) override;
        virtual void onNewDevice      (INDI::BaseDevice dp)     ;
        virtual void onRemoveDevice   (INDI::BaseDevice dp)     ;
        virtual void onNewProperty    (INDI::Property property) ;
        virtual void onRemoveProperty (INDI::Property property) ;
        virtual void onUpdateProperty (INDI::Property property) ;
    public slots:
        void connectIndiTimer(void);
        void OnAfterIndiConnectIndiTimer(void);
        // One-shot, scheduled by onAfterInit() only (not by connectIndi()
        // itself, unlike OnAfterIndiConnectIndiTimer() above which fires on
        // *every* connect, startup or a later manual reconnect alike) -
        // devatstart/confsatstart are specifically an "after instantiation"
        // behavior (Gilles' own wording), not a standing rule for every
        // future reconnect.
        void OnStartupConnectDevices(void);

    protected:
        /**
         * @brief INDI-specific event handler (Hook 2/3)
         *
         * Override of Basemodule's hook to handle INDI-specific events.
         * Called after onExternalEventBase() and before custom module's onExternalEvent().
         *
         * Do NOT call Basemodule::onExternalEventIndi() - it's empty by design.
         */
        bool onExternalEventIndi(OST::ExtEvent event) override;

        // Dispatched once, centrally, by onExternalEventIndi() whenever
        // "imgparms.stretch" changes. Default implementation redraws
        // _image's preview (see below) and calls refreshPreview() -
        // every module built on _image/loadImageFromBlob() gets this for
        // free, no override needed. Stacker overrides it with its own
        // logic instead, since it has no resident _image at all (it
        // re-reads the already-saved stack FITS from disk on demand).
        virtual void onStretchModeChanged();

        // Override to redraw/republish this module's own preview (plain
        // or with an overlay) from the frame already held in _image.
        // Called automatically by onStretchModeChanged() above - the
        // module itself should also call it right after
        // loadImageFromBlob()/loadImageFromFits() wherever an immediate
        // preview is wanted (pass it as that call's afterLoad lambda).
        // No-op by default (e.g. Allsky, whose stacked output can't be
        // retroactively re-stretched, never overrides this).
        virtual void refreshPreview() {}

        // The module's single resident working/preview frame - the latest
        // one received, not necessarily the one still being analyzed. The
        // only sanctioned way to assign it is through loadImageFromBlob()/
        // loadImageFromFits() below, which apply "imgparms.stretch"
        // automatically. Never read _image directly from code that
        // outlives a single synchronous call (in particular anything that
        // resumes later in an async callback, e.g. after StellarSolver's
        // own successSEP signal) - call currentImage() instead and keep
        // its returned snapshot for as long as the frame is needed. Doing
        // otherwise raced a concurrent loadImageFromBlob() (new BLOB on
        // the module's INDI client thread) reassigning _image to a brand
        // new, still-empty frame mid-analysis - confirmed live (SIGFPE on
        // a 0x0 image in Inspector::OnSucessSEP(), SIGSEGV in
        // StellarSolver's own worker thread reading a buffer _image no
        // longer owned).
        QSharedPointer<fileio> _image;

        // Guards only the swap of the _image member itself (a plain
        // pointer-sized reference-counted handle) - not the frame's
        // contents, and not whatever a caller goes on to do with a
        // snapshot afterwards. Needed because QSharedPointer's own
        // thread-safety guarantee covers two different instances
        // referring to the same object, not concurrent reads/writes of
        // the one instance (_image itself) shared by every module thread.
        // Recursive: loadImageFromBlob()/loadImageFromFits() hold it
        // across their own afterLoad() call, which routinely calls back
        // into refreshPreview() -> currentImage() on the very same
        // thread - a plain QMutex deadlocked there (confirmed live:
        // Focus/Navigator/Polar/Sequencer all hung mid-newBLOB()).
        QRecursiveMutex mImageMutex;

        // Thread-safe snapshot of the current frame: locks mImageMutex
        // just long enough to copy the shared pointer, then returns it
        // unlocked. The returned QSharedPointer keeps the frame alive for
        // as long as it's held, independently of whatever _image gets
        // reassigned to next - this is what makes it safe to carry across
        // an async gap (store it in a member, use it in a later callback)
        // instead of re-reading _image once execution resumes.
        QSharedPointer<fileio> currentImage();

        // Replaces _image with a freshly loaded BLOB frame, current
        // "imgparms.stretch" already applied, then runs afterLoad()
        // (e.g. to compute stats or call refreshPreview()) before
        // releasing mImageMutex - call from newBLOB() instead of
        // manually reassigning _image. Returns loadBlob()'s own
        // success/failure.
        bool loadImageFromBlob(INDI::PropertyBlob pblob, int histoSize = 64,
                                const std::function<void()> &afterLoad = nullptr);

        // Same as above, loading from a FITS file on disk instead of a
        // BLOB (e.g. a module's "load a reference frame from disk"
        // action).
        bool loadImageFromFits(const QString &path, const std::function<void()> &afterLoad = nullptr);

        // Issue #277 follow-up: StellarSolver's own work (SEP extraction /
        // astrometry solve) runs in a dedicated *child process*
        // (ostsolverhost, see libs/solverhost.cpp), one per module instance,
        // spawned lazily by findStars()/solveField() and killed by
        // releaseSolver() - never shared/pooled across modules. A first
        // attempt kept the in-process Solver object but made it lazily
        // constructed/destroyed (QScopedPointer + malloc_trim); that did
        // NOT reliably give memory back (glibc's malloc_trim() can only
        // release from the top of the heap down to the last live
        // allocation, and per-thread arenas compound the problem in a
        // busy, long-running, multi-threaded process - confirmed live via
        // /proc/<pid>/smaps). Killing a whole process is unconditional,
        // OS-enforced, and has none of those failure modes.
        //
        // _solver below is just a results cache, filled in from the
        // child's JSON reply - same field names as the old in-process
        // Solver class on purpose, so a starsFound()/fieldSolved() handler
        // reads it exactly the same way as before. Nothing here talks to
        // StellarSolver directly - that only happens inside the child.
        struct SolverResult
        {
            QList<FITSImage::Star> stars;
            float HFRavg = 99;
            float HFRavgDev = 0;
            int HFRZones = 1;
            QList<float> HFRavgZone, HFRavgDevZone, thetaAvgZone, thetaDevAvgZone,
                         aAxeAvgZone, bAxeAvgZone, eAxeAvgZone;
            FITSImage::Solution solution;
        };
        SolverResult _solver;

        // Bundle returned by a solveField() caller's buildRequest closure -
        // richer than plain Parameters because index folders / search
        // hints used to be set directly on a live stellarSolver instance
        // (Polar/Navigator), which no longer exists in this process; they
        // now travel to the child as part of the job request instead.
        // findStars() never needed any of this, so its own buildParams
        // still returns a plain Parameters.
        struct SolveFieldRequest
        {
            Parameters params;
            QStringList indexFolders;
            bool useScale = false;
            double scaleLow = 0, scaleHigh = 0;
            bool usePosition = false;
            double searchRaDeg = 0, searchDecDeg = 0;
        };

        // Snapshot of the frame _solver is currently working on, taken by
        // findStars()/solveField() right before kicking off the child
        // process's own asynchronous work. Read this instead of
        // currentImage() from a starsFound()/fieldSolved()/
        // fieldSolveFailed() handler - _image may already have moved on to
        // a newer frame by the time the signal actually fires.
        QSharedPointer<fileio> mAnalysisImage;

        // Runs SEP star extraction on the frame currently held by
        // currentImage(): snapshots it into mAnalysisImage, writes its
        // buffer to a /dev/shm file, and sends a "findstars" job to the
        // module's own solver child process (spawned on first use).
        // starsFound() is emitted once the child's reply arrives (always,
        // whether or not any star was actually found, and also on a
        // lower-level failure such as the child crashing - check
        // _solver.stars.size() same as before). On a real failure,
        // _solver.stars is cleared first (no stale data from a previous
        // frame) and starsFindFailed() also fires, for callers that need
        // to tell "solver failed" apart from "legitimately no stars".
        // Returns false without starting anything if there's no current
        // frame. zones matches the child's own zoning (1 = no zoning).
        bool findStars(const std::function<Parameters()> &buildParams, int zones = 1);

        // Same dance for the astrometry solve path, used by Polar/
        // Navigator. buildRequest returns a SolveFieldRequest instead of a
        // bare Parameters - put search hints (position/scale) and index
        // folders there instead of calling into a live stellarSolver
        // instance, which no longer exists here. Emits fieldSolved() on
        // success (read _solver.solution), fieldSolveFailed() otherwise
        // (a real solve failure or a lower-level child/IPC failure alike).
        bool solveField(const std::function<SolveFieldRequest()> &buildRequest);

        // Kills this module's solver child process (if any) and forgets
        // about it - findStars()/solveField() will lazily spawn a fresh
        // one next time either is called. Call once a module is done
        // analyzing for a while (a single shot just finished, a loop was
        // stopped, an abort was requested) - not between iterations of an
        // active loop, since that would pay the spawn cost again right
        // away for nothing. This is what actually frees the memory the
        // old in-process attempt could not reliably give back.
        void releaseSolver();

    protected:

        // Issue #294 - every INDI client callback (newDevice/newProperty/
        // updateProperty/removeProperty/newBLOB, in this class and every
        // module overriding its onXxx hooks) runs on this client's own
        // socket thread, which never runs a Qt event loop. Any model
        // access/mutation reachable from one of those callbacks needs to
        // run on this module's own main-thread affinity instead, where
        // the rest of the model (and the main thread serializing it for
        // web clients) actually lives. Safe to call from any thread -
        // fn itself always runs on this object's own thread. Replaces
        // four independent copies of the same QMetaObject::invokeMethod
        // one-liner (Focus/Sequencer's own postSmEvent(), two inline
        // lambdas in updateProperty() below).
        void invokeOnMainThread(std::function<void()> fn)
        {
            QMetaObject::invokeMethod(this, std::move(fn), Qt::QueuedConnection);
        }

        // Issue #294 - same reasoning as invokeOnMainThread() above, for
        // the rarer case where the caller needs an answer back before it
        // can decide what to do next (e.g. a state machine's own
        // isRunning()/isActive(), gating whether a heavy per-frame decode
        // even starts) rather than just handing work off. Blocks the
        // calling thread until fn() has actually run on this object's
        // own thread; a caller already on that thread just gets fn()
        // called directly (Qt::BlockingQueuedConnection deadlocks
        // otherwise). Template, so it stays header-only like
        // invokeOnMainThread() above - not meant to replace the three
        // existing whole-function bounces further down this file
        // (ensureSolverProcess/findStars/solveField solve a different
        // problem, QObject/QSocketNotifier thread affinity, and already
        // work).
        template <typename T>
        T invokeOnMainThreadBlocking(std::function<T()> fn)
        {
            if (QThread::currentThread() == thread())
                return fn();
            T result{};
            QMetaObject::invokeMethod(this, [&result, &fn]() { result = fn(); }, Qt::BlockingQueuedConnection);
            return result;
        }

        /* Indi helpers */
        bool disconnectIndi(void);
        bool connectAllDevices(void);
        bool disconnectAllDevices(void);
        bool connectDevice(QString deviceName);
        bool disconnectDevice(QString deviceName);
        bool loadDevicesConfs(void);
        bool sendModNewText  (QString deviceName, QString propertyName, QString elementName, QString text);
        bool sendModNewSwitch(QString deviceName, QString propertyName, QString elementName, ISState sw);
        bool sendModNewNumber(const QString &deviceName, const QString &propertyName, const QString &elementName,
                              const double &value);
        bool requestCapture(const QString &deviceName, const double &exposure, const double &gain, const double &offset);
        bool setCaptureFormat(const QString &deviceName);
        bool getModNumber(const QString &deviceName, const QString &propertyName, const QString &elementName, double &value);
        bool getModSwitch(const QString &deviceName, const QString &propertyName, const QString &elementName, bool &value);
        bool getModText(const QString &deviceName, const QString &propertyName, const QString &elementName, QString &value);

        bool frameSet(QString devicename, double x, double y, double width, double height);
        bool frameReset(QString devicename);
        bool createDeviceProperty(const QString &key, const QString &label, const QString &level1,
                                  const QString &level2, const QString &order, INDI::BaseDevice::DRIVER_INTERFACE interface);
        bool refreshDeviceslovs();
        bool defineMeAsFocuser();
        bool defineMeAsGuider();
        bool defineMeAsSequencer();
        bool defineMeAsImager();
        bool defineMeAsNavigator();
        bool defineMeAsPlanner();
        double getPixelSize(const QString &deviceName);
        double getSampling();
        bool isFocuser()
        {
            return mIsFocuser;
        }
        bool isGuider()
        {
            return mIsGuider;
        }
        bool isSequencer()
        {
            return mIsSequencer;
        }
        bool isImager()
        {
            return mIsImager;
        }
        bool isNavigator()
        {
            return mIsNavigator;
        }
        bool isOptic()
        {
            return mIsOptic;
        }
        bool isPlanner()
        {
            return mIsPlanner;
        }
        bool giveMeADevice(QString name, QString label, INDI::BaseDevice::DRIVER_INTERFACE interface);
        bool giveMeAnOptic();
        bool giveMeAnImage();
        bool giveMeAnEquipment();
        bool giveMeALocation();
        bool giveMeAnActions();
        bool giveMeAnActionsGroup(const QString &key, const QString &label, const QString &order = "0000");
        bool giveMeATarget();
        // Opt-in (issue #284): mirrors a fixed list of mount-related INDI
        // switch properties (direction, park/unpark, go-home, slew rate,
        // abort motion) as they appear/disappear on the "mount" device
        // registered via
        // giveMeADevice() - same create/update/remove mechanism as
        // IndiPanel's own generic property mirroring (indipanel.cpp), just
        // restricted to this known list instead of every property on
        // every device. See newProperty()/updateProperty()/
        // removeProperty()/onExternalEventIndi() below for the mechanism.
        void giveMeMountControls();
        // For a module running its own automated mount routine (e.g. a
        // centering sequence): disables every mount-control property
        // giveMeMountControls() mirrors, so a manual click on one of them
        // can't interfere with the routine in flight - re-enable with
        // enableMountControls() once it ends (success, failure or abort).
        // A no-op before giveMeMountControls() was ever called, or before
        // any of these properties exist yet.
        void disableMountControls();
        void enableMountControls();
        // Same mechanism as giveMeMountControls(), on the "focuser" device -
        // calls giveMeADevice("focuser", ...) itself, no separate call
        // needed. Direction, absolute/relative position, max, sync, abort,
        // reverse, backlash (toggle + steps), speed, timer. Unlike the
        // mount's, these are a mix of INDI switch and number properties -
        // both are mirrored.
        void giveMeAFocuser();
        // For a module running its own automated focuser routine (issue
        // #284): disables every focus-control property giveMeAFocuser()
        // mirrors, so a manual click on one of them can't interfere with
        // the routine in flight - re-enable with enableFocusControls()
        // once it ends (success, failure or abort). A no-op before
        // giveMeAFocuser() was ever called, or before any of these
        // properties exist yet.
        void disableFocusControls();
        void enableFocusControls();
        // Same mechanism as giveMeMountControls() - does NOT call
        // giveMeADevice("camera", ...) itself, unlike giveMeAFocuser():
        // nearly every imager module already registers "camera" on its
        // own, often under its own label (guider's "Guiding camera",
        // dummy's "Multipurpose camera"). Temperature/cooling ramp,
        // binning, abort exposure, frame ROI + reset, plus CCD_CONTROLS
        // (+ its CCD_CONTROLS_MODE auto switch) - the vendor-specific
        // gain/offset/noise-reduction knobs ZWO/PlayerOne/SVBony bundle
        // into that one property, mirrored whole with whatever elements
        // that camera's own SDK happens to expose, same principle as
        // TELESCOPE_HOME's variable Find/Set/Go set. QHY exposes most of
        // the same ground as separate standalone properties instead
        // (CCD_GAIN, CCD_OFFSET, CCD_AMP_GLOW, ...) - not covered here
        // yet.
        void giveMeCameraControls();
        // Same reasoning as disableMountControls()/enableMountControls().
        void disableCameraControls();
        void enableCameraControls();
        // Same mechanism as giveMeAFocuser() - calls giveMeADevice("filter",
        // ...) itself. Unlike mount/focuser, the mirrored control is a
        // single property (FILTER_SLOT, the current slot, writable): the
        // slot <-> name LOV is built centrally from FILTER_NAME rather than
        // mirroring FILTER_NAME itself as a separate property (issue #362) -
        // FILTER_NAME is a variable-length text vector, not a switch/number
        // one, so it doesn't fit the generic mirror createMountControlProperties()/
        // createFocusControlProperties() share. moveFilter() below replaces
        // each caller's own sendModNewNumber(..., "FILTER_SLOT",
        // "FILTER_SLOT_VALUE", ...).
        void giveMeAFilterWheel();
        // Same reasoning as disableMountControls()/enableMountControls().
        void disableFilterControls();
        void enableFilterControls();
        // Returns false without sending anything if no filter wheel is
        // assigned, it isn't reachable, or the slot/name isn't in the
        // current FILTER_NAME-derived LOV (stale grid line, wheel resized/
        // renamed since) - same guard sequencer.cpp/dofassistant.cpp each
        // had to hand-roll independently.
        bool moveFilter(int slot);
        bool moveFilter(const QString &name);
        // Slot -> name map built from the "filter" device's own FILTER_NAME
        // (1-based: slot i+1 is named by FILTER_NAME's i-th text) - the same
        // parsing giveMeAFilterWheel()'s own FILTER_SLOT mirror uses
        // internally, exposed standalone so a module with its own
        // bespoke filter LOV (sequencer.cpp's grid columns, dofassistant.cpp's
        // flat-filter switches, navigator.cpp's selection LOV) can keep it in
        // sync without re-parsing FILTER_NAME itself (issue #362) - does NOT
        // require giveMeAFilterWheel() to have been called. Empty if no
        // filter device is configured/reachable, or it has no FILTER_NAME.
        QMap<int, QString> filterWheelLov();
        bool setFocalLengthAndDiameter();
        bool setFocalLengthAndDiameter(QString device, double fl, double diam);

    protected:
        // Not private like the rest of this libindi-level override block
        // below: several modules (focus, polar, sequencer, allsky, meteo,
        // dummy) override this same method themselves instead of the
        // onUpdateProperty() hook, and need to chain up to it so the base
        // class's own CONNECTION-driven devices.* LOV refresh (issue
        // #231) still runs for them too.
        void updateProperty (INDI::Property property) override;

    private slots:
        // Parses one or more complete JSON lines out of mSolverRecvBuf as
        // they arrive from mSolverProc and dispatches each to
        // mPendingSolverCallback - see findStars()/solveField() above.
        void onSolverProcessOutput();

    private:
        // Returns mSolverProc, spawning it first if this is the first
        // call since construction or since the last releaseSolver().
        // Thread-safe: bounces itself onto this module's own thread first
        // if called from another one (own doc comment, indimodule.cpp).
        QProcess *ensureSolverProcess();
        // Writes the given raw buffer to a fresh /dev/shm file dedicated
        // to this module+pid, returning its path - deleted by whichever
        // mPendingSolverCallback consumes the matching response.
        QString writeAnalysisBuffer(const uint8_t *buffer, qint64 size);

        QProcess *mSolverProc = nullptr;
        QByteArray mSolverRecvBuf;
        // At most one job is ever in flight per child (the child's own
        // main loop handles one command at a time), so there is only
        // ever one request to match a response against.
        std::function<void(const QJsonObject &)> mPendingSolverCallback;
        // Guards against a stray non-JSON line on the child's stdout
        // (e.g. a diagnostic print some library sends straight to stdout
        // instead of stderr) being mistaken for the real response - the
        // child echoes back whatever id it was sent, and a line whose id
        // does not match is dropped instead of consuming
        // mPendingSolverCallback.
        int mNextSolverRequestId = 1;
        int mPendingSolverRequestId = -1;
        // The /dev/shm path behind the request mPendingSolverCallback is
        // waiting on - mPendingSolverCallback itself already deletes it
        // on every path that actually invokes it (response, timeout,
        // crash), but releaseSolver() called directly while a request is
        // still in flight (e.g. a module-level abort) discards the
        // callback unfired, which used to leak this file.
        QString mPendingShmPath;
        // Covers the whole round-trip, not just the child's own internal
        // safety net (solverhost.cpp's 20s/30s QTimer inside its own
        // QEventLoop) - that one only fires once the child reaches its
        // solve/extraction loop, so a child stuck before that point (or
        // whose event loop never spins at all) would otherwise leave the
        // caller waiting forever. findStars()/solveField() may be called
        // from a thread other than this module's own (same reasoning as
        // the Shoot()-after-slew fix) - each bounces its own whole body
        // onto this module's own thread first when that happens (own
        // comment, indimodule.cpp), so arming/stopping this timer are
        // always plain direct calls from there on.
        void onSolverTimeout();
        QTimer *mSolverTimeoutTimer = nullptr;


        void newDevice      (INDI::BaseDevice dp) override;
        void removeDevice   (INDI::BaseDevice dp) override;
        void newProperty    (INDI::Property property) override;
        void removeProperty (INDI::Property property) override;
        void serverDisconnected(int exit_code) override;

        // giveMeMountControls()/giveMeAFocuser() mechanism (issue #284) -
        // see their own comments above. mWantMountControls/
        // mWantFocuserControls gate all of it to near nothing for every
        // module that never calls either. Deliberately two fully
        // independent pairs, not one shared (device-role) mechanism - see
        // createMountControlProperties()'s own comment (indimodule.cpp) for
        // why.
        bool mWantMountControls = false;
        bool mWantFocuserControls = false;
        bool mWantCameraControls = false;
        bool mWantFilterControls = false;
        bool isMountControlProperty(INDI::Property property, QString &matchedName);
        void createMountControlProperties(INDI::Property property, const QString &name);
        bool isFocusControlProperty(INDI::Property property, QString &matchedName);
        void createFocusControlProperties(INDI::Property property, const QString &name);
        bool isCameraControlProperty(INDI::Property property, QString &matchedName);
        void createCameraControlProperties(INDI::Property property, const QString &name);
        // isFilterControlProperty() only ever matches FILTER_SLOT itself -
        // FILTER_NAME is never mirrored as its own property (see
        // giveMeAFilterWheel()'s own comment), just watched separately
        // (newProperty()/updateProperty() below) to keep FILTER_SLOT's LOV
        // in sync via refreshFilterWheelLov().
        bool isFilterControlProperty(INDI::Property property, QString &matchedName);
        void createFilterControlProperties(INDI::Property property, const QString &name);
        void refreshFilterWheelLov();
        // Picking a different "devices"."camera" while already connected
        // never disconnects/reconnects INDI (unlike an "equipments" profile
        // switch, which does and so gets a fresh newProperty() for
        // everything for free) - the previous camera's own mirrored
        // properties would otherwise linger forever, and the new one's
        // would never appear until something unrelated causes libindi to
        // redefine them. Tracked here since onExternalEventBase() already
        // applies the incoming value before onExternalEventIndi() runs, so
        // the datastore itself no longer has the old one by then.
        QString mLastCameraDevice;
        // Every INDI property name actually mirrored for mLastCameraDevice -
        // not just CAMERA_CONTROL_PROPERTIES itself, since
        // isCameraControlProperty() also generically matches a vendor's own
        // standalone gain/offset property (issue #361) under whatever name
        // that vendor picked. Deleting by the static whitelist alone would
        // leak that one forever once the camera is switched away from.
        // Mount/focuser/filter have no such generic fallback, so their own
        // whitelists stay sufficient for deletion.
        QStringList mLastCameraControlProperties;
        // Same idea as mLastCameraDevice above, for mount/focuser/filter.
        QString mLastMountDevice;
        QString mLastFocuserDevice;
        QString mLastFilterDevice;

        // serveractions.conserv/disconserv only ever mean "is the server
        // actually connected right now" - set from this single place so
        // every caller of connectIndi()/disconnectIndi() (a button click,
        // startup, connectIndiTimer()'s own retries) ends up with the
        // same, truthful switch state instead of each guessing it from
        // whichever action was requested.
        void updateServerActionSwitches();

        // Issue #276: generic exposure progress + capture timeout
        // watchdog for every imager module, driven entirely from
        // updateProperty() - CCD_EXPOSURE.CCD_EXPOSURE_VALUE for the
        // progress bar, CCD1 (the standard CCD image BLOB property,
        // same detection already used ad hoc per-module, issue #271)
        // as the "image actually arrived" signal. Device/exposure set
        // by requestCapture(), read back here - no per-module wiring.
        void onCaptureTimeout();
        // requestCapture()'s own early-return paths (device not found,
        // can't connect, exposure request rejected) used to just leave
        // the watchdog to time out naturally several seconds later for
        // a failure already known synchronously - resolves it right
        // away instead. Always called from requestCapture()'s own
        // thread, so stop() here needs no cross-thread marshalling
        // (unlike the CCD1 branch of updateProperty() above).
        void abortCapture(const QString &reason);
        static QString formatCaptureDuration(double seconds);
        QTimer *mCaptureTimeoutTimer = nullptr;
        QString mCaptureDeviceName;
        double mCaptureExposureSeconds = 0.0;

        bool mIsFocuser = false;
        bool mIsGuider = false;
        bool mIsSequencer = false;
        bool mIsImager = false;
        bool mIsNavigator = false;
        bool mIsOptic = false;
        bool mIsPlanner = false;
        // Logged once per outage, not on every connectIndiTimer() retry
        // (every 2s) while the server stays unreachable - reset back to
        // false as soon as a connect attempt succeeds again.
        bool mIndiConnectFailureLogged = false;
        // Set when disconnectIndi() is the one that actually disconnected
        // (a deliberate request, button or otherwise - never set by the
        // crash-recovery path in serverDisconnected(), which calls
        // disconnectServer() directly). While true, connectIndiTimer()'s
        // own 2s polling leaves the server alone instead of reconnecting
        // it right back within seconds of the request. Cleared by the
        // next connectIndi() call, from any source.
        bool mIndiManualDisconnect = false;
        double mFocal;
        double mDiam;
        double mRed;
        double mAperture;
    signals:
        void askedFrameReset(QString devicename);
        void requestCaptureDone();
        // Issue #277: fired once findStars()/solveField()'s asynchronous
        // StellarSolver work settles - read results from _solver and
        // mAnalysisImage, not _image (see their own comments above).
        void starsFound();
        // Emitted right alongside starsFound(), only on a real failure
        // (image load error, child timeout/crash) - not for a frame that
        // legitimately had no stars. _solver.stars is already cleared by
        // then, so existing starsFound() handlers that just check
        // stars.size() keep working unchanged; connect to this one too
        // only if a caller needs to react differently to an actual
        // failure (see Sequencer::OnSucessSEP()).
        void starsFindFailed();
        void fieldSolved();
        void fieldSolveFailed();
}
;
#endif
