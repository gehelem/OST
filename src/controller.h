#ifndef CONTROLLER_h_
#define CONTROLLER_h_
#include <QCoreApplication>
#include <QTimer>
#include <QElapsedTimer>
#include <QDateTime>
#include <QtSql/QSql>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
//#include <QtSql/QSqlError>
#include "qzeroconf.h"
//#include "maincontrol.h"
#include "wshandler.h"
#include "logger.h"
#include "translatemanager.h"
#include "globaldatastore.h"
#include "indibusclient.h"
#include <lovbase.h>
#include <QSet>

// Bare filename (not a path) - resolves relative to the working directory,
// exactly like the timestamped log files do (src/ost.cpp's own logFileOption
// default). Remembers the name of the last loaded/saved configuration
// (Controller::loadConf()/saveConf()) so a server started without
// --configuration can pick up where it left off instead of starting bare -
// read back once at startup in ost.cpp's own main() when that option is
// empty.
static const QString LAST_CONFIGURATION_FILE = "ostserver_lastconfiguration.txt";

// Relative subfolder of the webroot where ZipExportJob writes its archives
// (FZ, see controller.cpp) - created on demand.
static const QString ZIP_EXPORTS_SUBFOLDER = "/exports";

// One running or finished `zip` export job (FZ) - id, process and output
// path are set at launch, state/link once onZipExportFinished() runs.
struct ZipExportJob
{
    QString id;
    QProcess *process = nullptr;
    QString outputPath;        // absolute path to the .zip being written
    QString state;             // "running", "done" or "error"
    QString link;              // webroot-relative path, set once done
    qint64  createdAt = 0;     // epoch ms, QDateTime::currentMSecsSinceEpoch()
};

struct IndiDriverInfo
{
    QString label;
    QString binary;
    QString family;
    QString skeleton;
    bool    mdpd = false;
    // Catalog metadata from the driver XML (empty when absent).
    QString manufacturer;
    QString version;
    // Driver binary found in PATH or next to indiserver.
    bool    installed = false;
    // The exact live INDI device name on the bus right now, as opposed
    // to `label` (the static catalog entry) - identical to `label` for
    // a non-mdpd driver (exact-match resolution only ever succeeds when
    // they're the same string), but genuinely different for mdpd
    // drivers (e.g. catalog "QHY CCD" vs live "QHY CCD QHYminiCam8M").
    // Issue #273: the wizard needs this exact string to set an
    // equipments.<role> column, which must match a real device name.
    QString liveName;
};

// Live health of one INDI device, fed by IndiBusClient. Kept apart from
// IndiDriverInfo because entries of _activeIndiDrivers get replaced while
// the device itself stays the same.
struct IndiDeviceHealth
{
    QString     connection = "unknown"; // connected|connecting|disconnected|error|unknown
    QStringList interfaces;             // decoded DRIVER_INTERFACE bits
    QString     driverExec;
    QString     driverVersion;
    QString     message;                // last device message
    QString     messageTime;            // ISO-8601 UTC
};

// Equipment rig started with YE, published as controllerdata
// "activeequipment". drivers and devices are resolved from its equipments
// row; unresolved lists the device names with no driver found.
struct ActiveEquipment
{
    QString     name;
    QStringList drivers;
    QStringList devices;
    QStringList unresolved;
    QDateTime   since;

    void clear()
    {
        *this = ActiveEquipment();
    }
    QVariantMap toVariant() const
    {
        return
        {
            {"name", name}, {"drivers", drivers}, {"devices", devices}, {"unresolved", unresolved},
            {"startedAt", since.isValid() ? since.toString(Qt::ISODate) : QString()}
        };
    }
};

/*!
 * This class is the heart of OST
 * It dispatches events/orders/datas  from one layer to each other
 * - websocket traffic
 * - functional Modules
 */
class Controller : public QObject
{
        Q_OBJECT
    public:
        Controller(const QString &webroot, const QString &dbpath,
                   const QString &libpath, const QString &conf, const QString &indiserver,
                   const QString &ssl, const QString &sslCert, const QString &sslKey, const QString &lng, const QString &grant,
                   OST::Logger *logger, OST::TranslateManager *translate, const QString &banner, const QString &setAdminPassword,
                   const QString &gitSha, const QString &gitDate, const QString &gitMessage, const QString &gitTag,
                   const int systemWatchInterval, const int minFreePercent);
    signals:
        void controllerEvent(OST::ExtEvent  event);
        void otherModuleEvent(OST::EvType, QString, QString, QString, QVariant, int);
    private:
        QString _webroot;
        QString _dbpath;
        QString _libpath;
        QString _conf;
        QString _indiserver;
        QString _lng;
        QString _grant;
        QVariantMap _availableModuleLibs;
        QList<IndiDriverInfo> _indiDrivers;
        QList<IndiDriverInfo> _activeIndiDrivers;
        // Controller's own persistent event-driven bus connection (issue
        // #274 rethink) - replaces the old indi_getprop/indi_setprop CLI
        // snapshots: _activeIndiDrivers is now built from IndiBusClient's
        // deviceRegistered()/deviceGone() signals, not polled.
        IndiBusClient *_indiBus = nullptr;
        // Live device name -> health. Entries are removed when the device
        // leaves the bus, all are dropped on bus disconnect.
        QMap<QString, IndiDeviceHealth> _indiDeviceHealth;
        // Device names currently registered on the bus. Unlike
        // _activeIndiDrivers, which can hold an entry published before the
        // driver actually registered, this only lists devices really seen.
        QSet<QString> _busIndiDevices;
        // Binary -> UTC time OST asked to start it. Set by startIndiDriver()
        // (YL/YX/YW/YE), removed by stopIndiDriver() (YS/YF), cleared by
        // stopIndi() (YZ). Kept across a bus disconnect so a crashed
        // indiserver shows its drivers as exited.
        QMap<QString, QDateTime> _requestedIndiDrivers;
        // Requested binaries already logged as exited, to warn only once.
        QSet<QString> _exitedWarnedIndiDrivers;
        // Requested binaries that reached "running" since their request.
        // They are never "starting" again, so a crash right after start is
        // reported as exited without waiting for the start window.
        QSet<QString> _runningSeenIndiDrivers;
        // Keeps trying to (re)connect _indiBus, same retry idiom as
        // IndiModule's own connectIndiTimer - not a device-enumeration
        // poll, just a connection heartbeat.
        QTimer *_indiBusRetryTimer = nullptr;
        // Binaries started via the FIFO whose actual catalog entry isn't
        // known yet (mdpd - "multiple devices per driver" - the same
        // binary can register as more than one possible catalog label,
        // e.g. indi_qhy_ccd as "QHY CCD" or "Orion SSAG"). Resolved the
        // instant a matching device registers - see
        // onIndiBusDeviceRegistered().
        QSet<QString> _pendingMdpdBinaries;
        // When the (single, serialized) entry above went pending - a
        // binary that crashes/hangs before registering anything would
        // otherwise block every future mdpd start forever; checked
        // against a timeout in onIndiBusRetryTimer()'s own 2s tick.
        QDateTime _pendingMdpdSince;
        // Binaries whose next-registered device should be auto-connected
        // as soon as it appears (issue #273's auto-connect-after-start,
        // now itself event-driven instead of a fixed-delay guess).
        QSet<QString> _pendingAutoConnectBinaries;
        // Binary -> serial port to set on it once its next device
        // registers, consumed one-shot in onIndiBusDeviceRegistered() -
        // tier 2 (manually paired USB-serial devices) only, populated by
        // pairSerialDevice() and by startAndScan()'s own tier 2 lookup.
        QMap<QString, QString> _pendingSerialPortByBinary;
        // Single-shot timer that coalesces health-only publishes of
        // indiactivedrivers (messages, connection, driver info).
        QTimer *_indiHealthPublishTimer = nullptr;
        // Single-shot 0 ms timer that coalesces indidriverstatus recomputes
        // (each one scans /proc) requested in the same event loop pass.
        QTimer *_indiStatusTimer = nullptr;
        // Binaries whose last state was "exited" or "nodevice": the 2 s
        // retry tick leaves them to the system watch tick.
        QSet<QString> _settledIndiDrivers;
        // Driver binaries waiting to be started, in order. Only one mdpd
        // binary can be pending at a time (see startIndiDriver()), so mdpd
        // drivers wait in this queue: processIndiStartQueue() runs again
        // when a device registers and on each retry tick.
        QStringList _indiStartQueue;
        bool        _processingIndiStartQueue = false;
        // Equipment rig started with YE (empty name when none).
        ActiveEquipment _activeEquipment;
        // Device name -> driver binary, learned from DRIVER_EXEC each time a
        // device is live and kept in the database ("indidevicedrivers").
        // Resolves a rig device whose name matches no catalog label (e.g.
        // "ToupTek ATR2600C" vs catalog "Toupcam") while it is not running.
        QMap<QString, QString> _knownDeviceDrivers;
        WShandler   *wshandler;
        DBManager   *dbmanager;
        OST::Logger *mLogger;
        OST::TranslateManager *mTranslater;
        //Maincontrol *pMainControl;
        QProcess    *_process     = nullptr;
        QProcess    *_indiProcess = nullptr;
        pid_t        _indiPid     = 0;
        QZeroConf zeroConf;
        QFileSystemWatcher mFileWatcher;
        QStringList mFilesList;
        QStringList mFoldersList;
        QString mSelectedFolder;
        // Webroot items (files and/or folders, same path convention as
        // mFilesList/mFoldersList) currently picked for export - FA/FC
        // below. Left untouched by FZ, so another export can be started
        // right away from the same or a tweaked selection.
        QStringList mSelectedItems;
        QMap<QString, ZipExportJob> mZipJobs;
        int mNextZipJobId = 0;
        QString mBanner;
        QString mSetAdminPassword;
        int     mSystemWatchInterval;
        int     mMinFreePercent;
        QTimer  mSystemWatchTimer;
        QMap<QString, quint64> mNetPrevRx;
        QMap<QString, quint64> mNetPrevTx;
        QElapsedTimer          mNetTimer;
        QVariantMap mControllerData;
        QMap<QString, OST::LovBase*> mControllerLovs;
        GlobalDatastore* mGlobalDatastore = nullptr;

        // pGlobalOptic/pGlobalDevices/pGlobalLocation (optional, ML's own
        // extra keys): applied to the freshly created module via
        // IndiModule::applyOptic()/applyEquipmentSet()/applyLocation(), a
        // no-op on a module with no matching property (e.g. a module with
        // no "optic").
        bool loadModule(QString lib, QString label, QString profile, QString pGlobalOptic = QString(),
                         QString pGlobalDevices = QString(), QString pGlobalLocation = QString());
        void loadConf(const QString &pConf);
        void saveConf(const QString &pConf, const QVariantMap &pSetup = QVariantMap());
        void deleteConfiguration(const QString &pConf);
        // Creates pConf as a stored configuration with no modules, unlike
        // saveConf() which always snapshots whatever is currently loaded.
        void createConfiguration(const QString &pConf, const QVariantMap &pSetup = QVariantMap());
        // Updates just the equipment/optics setup of an existing stored
        // configuration, without touching its module list.
        void updateConfigurationSetup(const QString &pConf, const QVariantMap &pSetup);
        // Adds/updates or removes one module entry of a stored
        // configuration directly, without loading it or touching
        // whatever is currently running. pGlobalOptic/pGlobalDevices/
        // pGlobalLocation (all optional): applied the same way ML's own
        // globaloptic/globaldevices/globallocation are, once loadConf()
        // actually loads this entry (CA is storage only, no live module
        // exists yet).
        void addConfigurationModule(const QString &pConf, const QString &pLabel, const QString &pType, const QString &pProfile,
                                     const QString &pGlobalOptic = QString(), const QString &pGlobalDevices = QString(),
                                     const QString &pGlobalLocation = QString());
        void removeConfigurationModule(const QString &pConf, const QString &pLabel);
        // pConf's module map, reshaped to what saveDbConfiguration()
        // expects ({label,type,profile} per entry) from what
        // getDbConfiguration() actually returns ({moduletype,profilename}).
        QVariantMap configurationModules(const QString &pConf);
        void refreshAvailableConfigurations();
        void publishConfigurationSetups();
        void rememberLastConfiguration(const QString &pConf);
        void checkModules(bool pRescan = false);
        void checkIndiDrivers(void);
        void processOutput();
        void processError();
        void processIndiOutput();
        void processIndiError();
        void processFinished(int exitCode, QProcess::ExitStatus exitStatus);
        void startPublish();
        void startIndi(void);
        void stopIndi(void);
        void setIndiServerState(bool running);
        void startIndiDriver(const QString &pDriver);
        void stopIndiDriver(const QString &pDriver);
        void reloadIndiDriver(const QString &pDriver);
        void connectIndiDriver(const QString &pDriver);
        void disconnectIndiDriver(const QString &pDriver);
        const IndiDriverInfo *bestCatalogMatchForLiveName(const QString &deviceLabel);
        // Sets the pending serial port and schedules the pending auto-connect
        // of a device that just got attributed to pBinary.
        void applyPendingIndiStartActions(const QString &deviceName, const QString &pBinary);
        // True when a device of pBinary is registered on the bus.
        bool indiBinaryHasBusDevice(const QString &pBinary) const;
        QVariantList scanIndiOsProcesses() const;
        void killIndiProcess(qint64 pPid);
        QVariantList scanUsbDevices() const;
        void startAndScan();
        // Adds drivers to _indiStartQueue (no duplicates) and processes it.
        void queueIndiDrivers(const QStringList &pDrivers);
        // Starts the queued drivers. An mdpd driver stays queued while
        // another mdpd driver is still waiting for its device.
        void processIndiStartQueue();
        // True when the binary has more than one catalog entry.
        bool isMdpdBinary(const QString &pBinary) const;
        QList<IndiDriverInfo> catalogEntriesForBinary(const QString &pBinary) const;
        // True when indiserver reads the FIFO (driver start/stop possible).
        bool indiFifoWritable() const;
        // Adds pBinary to _requestedIndiDrivers. pNewStart: a new process
        // was launched, so the start time and the per-run flags are reset;
        // otherwise an existing request keeps its start time.
        void markIndiDriverRequested(const QString &pBinary, bool pNewStart);
        // Removes pBinary from _requestedIndiDrivers and the per-run flags.
        void forgetIndiDriverRequest(const QString &pBinary);
        // Equipment rigs (rows of GlobalDatastore "equipments" - one row
        // per device now, several rows share the same rig name).
        // Reads every row of one rig into { device, role } entries. Empty
        // if the rig does not exist.
        QVariantList equipmentDevices(const QString &pName);
        // Resolves the driver binaries a rig's entries need: resolveDeviceDriver()
        // for each one, except role "driver" whose own device value
        // already is the binary. Device names with no driver go to pUnresolved.
        QStringList equipmentDrivers(const QVariantList &pEntries, QStringList &pDevices, QStringList &pUnresolved);
        // Driver binary of one device name, "" if not found. In order:
        // 1. the binary of the live device entry,
        // 2. its DRIVER_EXEC,
        // 3. the binary learned the last time it was live (_knownDeviceDrivers),
        // 4. the catalog entry whose label matches the name (bestCatalogMatchForLiveName()),
        // 5. driverFromManufacturer() within pFamily.
        QString resolveDeviceDriver(const QString &pDevice, const QString &pFamily);
        // Parts of startEquipment(): release the drivers of the started rig
        // that are not in pDrivers; start indiserver if OST manages it and
        // it does not run (false when not managed); connect the devices
        // already on the bus that are not connected.
        void releaseDriversNotIn(const QStringList &pDrivers);
        bool ensureIndiServer();
        void connectBusDevices(const QStringList &pDevices);
        // YE: starts the indiserver if needed, starts every driver of the
        // rig and connects its devices. YF: stops the drivers of the rig.
        void startEquipment(const QString &pName);
        void stopEquipment(const QString &pName);
        // Removes a driver from the start queue and stops it, or disconnects
        // its devices when indiserver is not managed by OST (no FIFO).
        void releaseIndiDriver(const QString &pBinary);
        // Publishes controllerdata "activeequipment".
        void publishActiveEquipment();
        // Stores device -> binary in _knownDeviceDrivers and the database
        // when it changed.
        void rememberDeviceDriver(const QString &pDevice, const QString &pBinary);
        // Catalog binary for a device name from its manufacturer: the only
        // binary of pFamily ("" = any) whose manufacturer starts the device
        // name (case-insensitive). "" when none or ambiguous.
        QString driverFromManufacturer(const QString &pDevice, const QString &pFamily) const;
        QVariantList scanSerialDevices() const;
        void pairSerialDevice(const QString &pKey, const QString &pPort, const QString &pBinary);
        void unpairSerialDevice(const QString &pKey);
        QVariantList activeIndiDriversToVariant() const;
        // Publishes indiactivedrivers only if it differs from the last
        // value sent, without recomputing indidriverstatus (health does
        // not change driver states). Called by _indiHealthPublishTimer.
        void publishActiveIndiDriversIfChanged();
        // Schedules publishActiveIndiDriversIfChanged() (coalesced).
        void scheduleIndiHealthPublish();
        // Rebuilds indidriverstatus (one entry per driver binary, with a
        // state) and publishes it only when it changed. The second form
        // reuses a process list already read from /proc.
        void updateIndiDriverStatus();
        void updateIndiDriverStatus(const QVariantList &osProcesses);
        // Parts of updateIndiDriverStatus(): the state list (no side
        // effect), then the state-tracking sets and warnings.
        QVariantList computeIndiDriverStates(const QVariantList &osProcesses) const;
        QSet<QString> applyIndiDriverStateChanges(const QVariantList &list);
        // Runs updateIndiDriverStatus() once at the end of this event loop
        // pass, whatever the number of requests.
        void scheduleIndiDriverStatus();
        void logInfo(const QString &message);
        void logInfo(const QString &message, const QVariantList &args);
        void logError(const QString &message);
        void logError(const QString &message, const QVariantList &args);
        void logCritical(const QString &message);
        void logCritical(const QString &message, const QVariantList &args);
        void logDebug(const QString &message);
        void logDebug(const QString &message, const QVariantList &args);
        void updateControllerData(QString key, QVariant data);
        // Stores and sends one controller data key, with no side effect.
        void sendControllerData(const QString &key, const QVariant &data);
        void selectFolder(const QString &folder);
        void toggleSelectedItem(const QString &item, bool selected);
        void clearSelection();
        void startZipExport();
        void onZipExportFinished(const QString &jobId, int exitCode, QProcess::ExitStatus exitStatus);
        void publishZipJobs();
        void purgeLogs(const QStringList &sources);

        QJsonObject getModulesDump(QString clientgrant, QString clientLanguage);
        QString getBanner(void)
        {
            return mBanner;
        }

        QMap<QString, OST::LovBase*> getControllerLovs()
        {
            return mControllerLovs;
        }
        bool createControllerLov(const QString &lovName, OST::LovBase* pLov);
        bool deleteControllerLov(const QString &lovName);
        void updateProfilesLovs(const QVariantMap &r);
        void forceAdminPassword(const QString &pw);


    private slots:
        void onModuleEvent(OST::EvType evt, QVariant data, OST::ElementBase* elt, OST::PropertyBase* prp, OST::LovBase* lov,
                           Datastore* mod);
        void onControllerLovChanged();
        void onExternalEvent(OST::ExtEvent event);
        void onInterModuleRequest(OST::ExtEvent event);
        void OnClientEvent(OST::ExtEvent event, QWebSocket* client, QString clientgrant);
        //void OnMainCtlEvent(const QString &pEventType, const QString  &pEventModule, const QString  &pEventKey,
        //                    const QVariantMap &pEventData);
        void OnFileWatcherEvent(const QString &pEvent);
        void OnFileChangeEvent(const QString &pEvent);
        void onSystemWatch();
        void onIndiBusConnected();
        void onIndiBusDisconnected();
        void onIndiBusDeviceRegistered(QString deviceName);
        void onIndiBusDeviceGone(QString deviceName);
        void onIndiBusDeviceConnected(QString deviceName);
        void onIndiBusConnectionChanged(QString deviceName, QString connection);
        void onIndiBusDriverInfo(QString deviceName, QString driverExec, QString driverVersion,
                                 uint interfaces);
        void onIndiBusMessage(QString deviceName, QString message, QString time);
        void onIndiBusRetryTimer();

};
#endif
