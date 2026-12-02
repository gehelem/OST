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
    // The exact live INDI device name on the bus right now, as opposed
    // to `label` (the static catalog entry) - identical to `label` for
    // a non-mdpd driver (exact-match resolution only ever succeeds when
    // they're the same string), but genuinely different for mdpd
    // drivers (e.g. catalog "QHY CCD" vs live "QHY CCD QHYminiCam8M").
    // Issue #273: the wizard needs this exact string to set an
    // equipments.<role> column, which must match a real device name.
    QString liveName;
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

        bool loadModule(QString lib, QString label, QString profile);
        void loadConf(const QString &pConf);
        void saveConf(const QString &pConf);
        void deleteConfiguration(const QString &pConf);
        void rememberLastConfiguration(const QString &pConf);
        void loadIndiConfiguration(const QString &pConf);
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
        QVariantList scanIndiOsProcesses() const;
        void killIndiProcess(qint64 pPid);
        QVariantList scanUsbDevices() const;
        void startAndScan();
        QVariantList scanSerialDevices() const;
        void pairSerialDevice(const QString &pKey, const QString &pPort, const QString &pBinary);
        void unpairSerialDevice(const QString &pKey);
        QVariantList activeIndiDriversToVariant() const
        {
            QVariantList list;
            for (const auto &drv : _activeIndiDrivers)
            {
                QVariantMap m;
                m["label"]  = drv.label;
                m["binary"] = drv.binary;
                m["family"] = drv.family;
                m["name"]   = drv.liveName.isEmpty() ? drv.label : drv.liveName;
                list.append(m);
            }
            return list;
        }
        void logInfo(const QString &message);
        void logInfo(const QString &message, const QVariantList &args);
        void logError(const QString &message);
        void logError(const QString &message, const QVariantList &args);
        void logCritical(const QString &message);
        void logCritical(const QString &message, const QVariantList &args);
        void logDebug(const QString &message);
        void logDebug(const QString &message, const QVariantList &args);
        void updateControllerData(QString key, QVariant data);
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
        void onIndiBusRetryTimer();

};
#endif
