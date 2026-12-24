#include "controller.h"
#include "dbmanager.h"
#include <QNetworkInterface>
#include <QAbstractSocket>
#include <QDirIterator>
#include <QFileSystemWatcher>
#include <QFileInfo>
#include <QHostInfo>
#include <QDomDocument>
#include <QThread>
#include <algorithm>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/statvfs.h>
#include <QRegularExpression>
#include <QSet>
#include <QDir>
#include <QTextStream>
#include <QDateTime>
#include "model/element/common.h"
#include "libs/utils/modulejsondumper.h"
/*!
 * ... ...
 */

#ifdef Q_OS_IOS
#define	OS_NAME		"iOS"
#elif defined(Q_OS_MAC)
#define	OS_NAME		"Mac"
#elif defined(Q_OS_ANDROID)
#define	OS_NAME		"Android"
#elif defined(Q_OS_LINUX)
#define	OS_NAME		"Linux"
#elif defined(Q_OS_WIN)
#define	OS_NAME		"Windows"
#elif defined(Q_OS_FREEBSD)
#define	OS_NAME		"FreeBSD"
#else
#define	OS_NAME		"Some OS"
#endif


// FIFO indiserver reads its driver start/stop commands from.
static const char *const INDI_FIFO_PATH = "/tmp/ostserverIndiFIFO";

// Fixed roles a GlobalDatastore "equipments" row's "device" column can
// hold, one row per device (issue #368 follow-up: a rig can now have
// several devices under the same role, e.g. two cameras sharing one
// mount/guide camera). "driver" is a pseudo-role: its own "device" value
// is a raw driver binary name rather than a live INDI device name, the
// replacement for the old free-text "drivers" column (one row per extra
// binary instead of a space-separated string).
static const QStringList EQUIPMENT_ROLES =
{
    "camera", "mount", "focuser", "filter", "guidecamera", "guidest4", "gps", "dome", "weather", "driver"
};

// Catalog family searched when resolving a role's device driver by
// manufacturer ("" = any family). No entry for "driver": its own device
// value already is the binary, never resolved.
static const QMap<QString, QString> EQUIPMENT_ROLE_FAMILY =
{
    {"camera", "CCDs"}, {"guidecamera", "CCDs"}, {"mount", "Telescopes"}, {"focuser", "Focusers"},
    {"filter", "Filter Wheels"}, {"dome", "Domes"}, {"weather", "Weather"}, {"gps", ""}, {"guidest4", ""}
};

// Live device name of an entry: liveName once known, else the catalog label.
static QString liveDeviceName(const IndiDriverInfo &d)
{
    return d.liveName.isEmpty() ? d.label : d.liveName;
}

Controller::Controller(const QString &webroot, const QString &dbpath,
                       const QString &libpath, const QString &conf, const QString &indiserver,
                       const QString &ssl, const QString &sslCert, const QString &sslKey, const QString &lng, const QString &grant,
                       OST::Logger *logger, OST::TranslateManager *translate, const QString &banner, const QString &setAdminPassword,
                       const QString &gitSha, const QString &gitDate, const QString &gitMessage, const QString &gitTag,
                       const int systemWatchInterval, const int minFreePercent)
    :       _webroot(webroot),
            _dbpath(dbpath),
            _libpath(libpath),
            _conf(conf),
            _indiserver(indiserver),
            _lng(lng),
            _grant(grant),
            mLogger(logger),
            mTranslater(translate),
            mBanner(banner),
            mSetAdminPassword(setAdminPassword),
            mSystemWatchInterval(systemWatchInterval),
            mMinFreePercent(minFreePercent)
{
    // Register meta types for queued signal/slot connections
    // Must be done before any connect() calls that use these types
    qRegisterMetaType<OST::LogLevel>("OST::LogLevel");
    qRegisterMetaType<OST::EvType>("OST::EvType");

    QVariantMap g;
    g["Githash"] = gitSha;
    g["Gitdate"] = gitDate;
    g["Gitmessage"] = gitMessage;
    g["Gittag"] = gitTag;
    mControllerData["git"] = g;
    mControllerData["banner"] = mBanner;
    mControllerData["indiserver"] = indiserver;


    startPublish();

    // Configure Logger with TranslateManager
    mLogger->setTranslateManager(mTranslater, _lng);

    // Configure WShandler
    wshandler = new WShandler(this, ssl, sslCert, sslKey, _grant);
    wshandler->setTranslateManager(mTranslater);
    wshandler->setLogger(mLogger);
    connect(wshandler, &WShandler::externalEvent, this, &Controller::onExternalEvent);
    connect(wshandler, &WShandler::clientEvent, this, &Controller::OnClientEvent);

    // Configure DBManager
    dbmanager = new DBManager();
    dbmanager->dbInit(_dbpath, "controller");
    forceAdminPassword(mSetAdminPassword);
    wshandler->dbmanager = dbmanager;

    // Connect DBManager to log system
    connect(dbmanager, &Basemodule::logSignal, mLogger, &OST::Logger::onLog);
    connect(dbmanager, &Basemodule::logSignal, wshandler, &WShandler::onLog);

    // create controller lovs
    OST::LovString* ls = new OST::LovString("availableconfs");
    createControllerLov("availableconfs", ls);

    ls = new OST::LovString("optics");
    createControllerLov("optics", ls);
    ls = new OST::LovString("servers");
    createControllerLov("servers", ls);
    ls = new OST::LovString("equipments");
    createControllerLov("equipments", ls);
    ls = new OST::LovString("locations");
    createControllerLov("locations", ls);

    // Fixed roles an "equipments" grid row's "device" column can be: one
    // row per device now (issue #368 follow-up: a rig with two cameras
    // sharing one mount/guide camera needs more than one row per role),
    // "driver" being the pseudo-role that replaces the old free-text
    // "drivers" column - one row per extra binary instead of a
    // space-separated string. Static, never rebuilt from the grid.
    ls = new OST::LovString("equipmentroles");
    createControllerLov("equipmentroles", ls);
    for (const QString &role : EQUIPMENT_ROLES) ls->lovAdd(role, role);

    // Shared datastore — static, always available, created before any module
    mGlobalDatastore = new GlobalDatastore("GlobalDatastore", "Global data", "default", {});
    mGlobalDatastore->setParent(this);
    mGlobalDatastore->dbInit(_dbpath, "GlobalDatastore");
    mGlobalDatastore->loadProfile("default");
    connect(mGlobalDatastore, &Basemodule::moduleEvent,  this,       &Controller::onModuleEvent);
    connect(mGlobalDatastore, &Basemodule::moduleEvent,  wshandler,  &WShandler::onModuleEvent);
    connect(mGlobalDatastore, &Basemodule::logSignal,    mLogger,    &OST::Logger::onLog);
    connect(mGlobalDatastore, &Basemodule::logSignal,    wshandler,  &WShandler::onLog);
    connect(this, &Controller::controllerEvent, mGlobalDatastore, &Basemodule::onExternalEventRoot);
    mGlobalDatastore->onAfterInit();
    mGlobalDatastore->registerLov("optics", "name", "name",
                                  static_cast<OST::LovString*>(mControllerLovs["optics"]));
    mGlobalDatastore->registerLov("servers", "name", "name",
                                  static_cast<OST::LovString*>(mControllerLovs["servers"]));
    mGlobalDatastore->registerLov("equipments", "name", "name",
                                  static_cast<OST::LovString*>(mControllerLovs["equipments"]));
    mGlobalDatastore->registerLov("locations", "name", "name",
                                  static_cast<OST::LovString*>(mControllerLovs["locations"]));

    wshandler->onModuleEvent(OST::EvType::aa, QVariant(), nullptr, nullptr, nullptr, mGlobalDatastore);

    if (_libpath == "")
    {
        //_libpath=QCoreApplication::applicationDirPath();
    }
    else
    {
        QCoreApplication::addLibraryPath(_libpath);
    }
    QCoreApplication::addLibraryPath("/usr/lib/ost");
    QCoreApplication::addLibraryPath("/usr/lib");
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath());

    checkModules();
    checkIndiDrivers();

    updateControllerData("libraries", _availableModuleLibs);
    {
        QVariantList driverList;
        for (const auto &drv : _indiDrivers)
        {
            QVariantMap m;
            m["label"]  = drv.label;
            m["binary"] = drv.binary;
            m["family"] = drv.family;
            m["mdpd"]   = drv.mdpd;
            m["manufacturer"] = drv.manufacturer;
            m["version"]      = drv.version;
            m["installed"]    = drv.installed;
            driverList.append(m);
        }
        updateControllerData("indidrivers", driverList);
    }
    {
        QJsonObject known;
        dbmanager->getDbProfile("indidevicedrivers", "default", known);
        for (auto it = known.constBegin(); it != known.constEnd(); ++it)
            _knownDeviceDrivers.insert(it.key(), it.value().toString());
    }
    // First value, so the key is always present in the dump.
    updateIndiDriverStatus();
    publishActiveEquipment();

    // Controller's own persistent bus connection (issue #274 rethink) -
    // created unconditionally, independent of whether OST manages the
    // embedded indiserver process itself (_indiserver == "Y") or talks to
    // one started elsewhere (== "N"): either way this is just a client
    // connecting to localhost:7624. _indiBusRetryTimer keeps attempting
    // connectServer() until it succeeds, then again after any later drop -
    // same retry idiom as IndiModule::connectIndiTimer(), not a polling
    // query.
    _indiBus = new IndiBusClient(this);
    _indiBus->setServer("localhost", 7624);
    connect(_indiBus, &IndiBusClient::busConnected,        this, &Controller::onIndiBusConnected);
    connect(_indiBus, &IndiBusClient::busDisconnected,     this, &Controller::onIndiBusDisconnected);
    connect(_indiBus, &IndiBusClient::deviceRegistered,    this, &Controller::onIndiBusDeviceRegistered);
    connect(_indiBus, &IndiBusClient::deviceGone,          this, &Controller::onIndiBusDeviceGone);
    connect(_indiBus, &IndiBusClient::deviceConnected,     this, &Controller::onIndiBusDeviceConnected);
    connect(_indiBus, &IndiBusClient::deviceConnectionChanged, this, &Controller::onIndiBusConnectionChanged);
    connect(_indiBus, &IndiBusClient::deviceDriverInfo,    this, &Controller::onIndiBusDriverInfo);
    connect(_indiBus, &IndiBusClient::deviceMessage,       this, &Controller::onIndiBusMessage);
    _indiBusRetryTimer = new QTimer(this);
    connect(_indiBusRetryTimer, &QTimer::timeout, this, &Controller::onIndiBusRetryTimer);
    _indiBusRetryTimer->start(2000);
    _indiHealthPublishTimer = new QTimer(this);
    _indiHealthPublishTimer->setSingleShot(true);
    _indiHealthPublishTimer->setInterval(300);
    connect(_indiHealthPublishTimer, &QTimer::timeout, this, &Controller::publishActiveIndiDriversIfChanged);
    _indiStatusTimer = new QTimer(this);
    _indiStatusTimer->setSingleShot(true);
    _indiStatusTimer->setInterval(0);
    connect(_indiStatusTimer, &QTimer::timeout, this, [this]() { updateIndiDriverStatus(); });

    if (_indiserver != "N")
    {
        this->startIndi();
    }
    // "N": OST doesn't manage an embedded indiserver, so there is no
    // process of its own to start here - _indiBusRetryTimer above already
    // keeps trying to reach whatever indiserver is listening on
    // localhost:7624, same as for "Y".

    // Empty here means genuinely nothing to load (no --configuration, and
    // no LAST_CONFIGURATION_FILE to fall back to either - see ost.cpp's
    // own main()) - skip rather than logging a confusing "Configuration
    // not found" for a load nobody actually asked for. loadConf() already
    // republishes availableconfs itself, so only do it here on the skipped
    // path - otherwise a fresh start with nothing to load leaves clients
    // with no configuration list at all, even though saved configurations
    // exist in the DB.
    if (!_conf.isEmpty()) loadConf(_conf);
    else refreshAvailableConfigurations();
    publishConfigurationSetups();

    // Export selection/jobs (FA/FC/FZ) - empty at startup, seeded here so
    // a fresh dump already carries both keys instead of a client having to
    // treat their absence as "empty" on its own.
    updateControllerData("selecteditems", QVariant(mSelectedItems));
    updateControllerData("zipjobs", QVariant(QVariantList()));

    //check existing folders
    mSelectedFolder = webroot;
    mFileWatcher.addPath(mSelectedFolder);
    QDir dir(webroot);
    QDirIterator itFolders(webroot, QDirIterator::Subdirectories);
    while (itFolders.hasNext())
    {
        QString d = itFolders.next();
        d.replace(webroot, "");
        if (d.endsWith("/.") || d.endsWith("/.."))
        {
            QString dd = d;
            dd.replace("/..", "");
            dd.replace("/.", "");
            if (!mFoldersList.contains(dd))
            {
                //mFileWatcher.addPath(webroot + dd);
                mFoldersList.append(dd);
            }
        }
    }
    //check existing files
    QDirIterator itFiles(mSelectedFolder, QDirIterator::NoIteratorFlags);
    while (itFiles.hasNext())
    {
        QString d = itFiles.next();
        d.replace(mSelectedFolder, "");
        if (!d.endsWith("/.") && !d.endsWith("/..") && !mFoldersList.contains(d))
        {
            mFilesList.append(d);
        }
    }
    wshandler->processFileEvent("foldersdump", mFoldersList);
    wshandler->processFileEvent("filesdump", mFilesList);

    //watch modifications
    QObject::connect(&mFileWatcher, &QFileSystemWatcher::directoryChanged, this, &Controller::OnFileWatcherEvent);
    QObject::connect(&mFileWatcher, &QFileSystemWatcher::fileChanged, this, &Controller::OnFileChangeEvent);
    QVariantMap r;
    dbmanager->getDbProfiles(r);
    updateControllerData("profiles", r);
    updateProfilesLovs(r);

    // Always on now (issue #272) - ost.cpp already guarantees a positive
    // interval, it can no longer be disabled via a 0 value.
    connect(&mSystemWatchTimer, &QTimer::timeout, this, &Controller::onSystemWatch);
    mSystemWatchTimer.start(mSystemWatchInterval * 1000);
    mNetTimer.start();
    logInfo("System watch started, interval: %1s", {mSystemWatchInterval});
}


bool Controller::loadModule(QString lib, QString label, QString profile, QString pGlobalOptic,
                             QString pGlobalDevices, QString pGlobalLocation)
{
    QString name = label;
    name.replace(" ", "");

    QList<Basemodule *> mods = findChildren<Basemodule *>(QString(), Qt::FindChildrenRecursively);
    for (Basemodule *m : mods)
    {
        if (m->getModuleName() == name)
        {
            logError("Module %1 already loaded - can't load twice", {name});
            return false;
        }
    }

    QString lowerlib = lib.toLower();
    QLibrary library("libost" + lowerlib);
    if (!library.load())
    {
        logError("Error loadin library %1 - %2", {name, library.errorString()});
        return false;
    }

    typedef Basemodule *(*CreateModule)(QString, QString, QString, QVariantMap);
    CreateModule createmodule = (CreateModule)library.resolve("initialize");
    if (!createmodule)
    {
        logError("Could not initialize module from library %1 ", {lowerlib});
        return false;
    }
    Basemodule *mod = createmodule(name, label, profile, _availableModuleLibs);
    if (!mod)
    {
        logError("Could not instanciate module from library %1 ", {lowerlib});
        return false;
    }
    mod->setParent(this);
    mod->setWebroot(_webroot);
    mod->setMinFreePercent(mMinFreePercent);
    mod->setGlobalDatastore(mGlobalDatastore);
    mod->setObjectName(name);
    mod->dbInit(_dbpath, name);
    mod->loadProfile(profile);
    mod->updateProfilesLov();
    QVariantMap profs;
    dbmanager->getDbProfiles(mod->metaObject()->className(), profs);
    connect(mod, &Basemodule::moduleEvent, this, &Controller::onModuleEvent);
    connect(mod, &Basemodule::interModuleRequest, this, &Controller::onInterModuleRequest);
    connect(mod, &Basemodule::moduleEvent, wshandler, &WShandler::onModuleEvent);

    //connect(mod, &Basemodule::loadOtherModule, this, &Controller::loadModule);
    connect(this, &Controller::controllerEvent, mod, &Basemodule::onExternalEventRoot);
    connect(this, &Controller::otherModuleEvent, mod, &Basemodule::onOtherModuleEvent);

    // Connect module to log system
    connect(mod, &Basemodule::logSignal, mLogger, &OST::Logger::onLog);
    connect(mod, &Basemodule::logSignal, wshandler, &WShandler::onLog);

    QList<Basemodule *> othermodules = findChildren<Basemodule *>(QString(), Qt::FindChildrenRecursively);
    for (Basemodule *othermodule : othermodules)
    {
        if (othermodule->getModuleName() != mod->getModuleName())
        {
            //connect(othermodule, &Basemodule::moduleStatusRequest, mod, &Basemodule::OnModuleStatusRequest);
            //connect(othermodule, &Basemodule::moduleStatusAnswer, mod, &Basemodule::OnModuleStatusAnswer);
            //connect(mod, &Basemodule::moduleStatusRequest, othermodule, &Basemodule::OnModuleStatusRequest);
            //connect(mod, &Basemodule::moduleStatusAnswer, othermodule, &Basemodule::OnModuleStatusAnswer);
            //connect(othermodule, &Basemodule::moduleEvent, mod, &Basemodule::onOtherModuleEvent);
            //connect(mod, &Basemodule::moduleEvent, othermodule, &Basemodule::onOtherModuleEvent);
            //connect(mod, &Datastore::moduleEvent, othermodule, &Basemodule::OnExternalEvent);
        }
    }

    mod->onAfterInit();
    wshandler->onModuleEvent(OST::EvType::aa, QVariant(), nullptr, nullptr, nullptr, mod);

    // ML's own optional extra keys - a no-op whenever the module has no
    // matching property at all (e.g. a module with no "optic"), same as
    // picking one from its own panel after load would be.
    if (IndiModule *indiMod = qobject_cast<IndiModule *>(mod))
    {
        if (!pGlobalOptic.isEmpty()) indiMod->applyOptic(pGlobalOptic, true);
        if (!pGlobalLocation.isEmpty()) indiMod->applyLocation(pGlobalLocation);
        if (!pGlobalDevices.isEmpty()) indiMod->applyEquipmentSet(pGlobalDevices);
    }

    // Keyed by module TYPE (the library name, e.g. libostfocus -> "focus"),
    // NOT infos.template: a template is only a display hint ("use this
    // rendering"), entirely optional and orthogonal to what a module
    // actually is - two different libraries can share one generic template
    // (e.g. anything using "default"), and grouping "loaded modules" by
    // template would wrongly merge them. Gilles, 2026-09-26, catching this
    // exact conflation: "on est tombe dans un piege qui casse tout ...
    // c'est sur cette clef [le type] qu'on doit enregistrer les profils ...
    // et pas du template !!!". lowerlib is already the module type here.
    QString lovname = "loadedModules-" + lowerlib;
    if (!mControllerLovs.contains(lovname))
    {
        OST::LovString* ls = new OST::LovString(lovname);
        createControllerLov(lovname, ls);
    }
    OST::LovString* ls = static_cast<OST::LovString*>(mControllerLovs[lovname]);
    if (!ls->contains(name)) ls->lovAdd(name, name);

    // One "family-<name>" lov per family the module declared for itself at
    // init (Basemodule::declareFamily(), called from e.g. IndiModule's
    // defineMeAsGuider()) - lets another module's slot pick any loaded
    // module with a given capability, not just a given type (Gilles,
    // 2026-09-26: Sequencer should be able to use a BlindPEC instance as
    // its guiding slave exactly like a Guider one, since both declare
    // family "guiding").
    for (const QString &family : mod->getFamilies())
    {
        QString flovname = "loadedFamilies-" + family;
        if (!mControllerLovs.contains(flovname))
        {
            OST::LovString* fls = new OST::LovString(flovname);
            createControllerLov(flovname, fls);
        }
        OST::LovString* fls = static_cast<OST::LovString*>(mControllerLovs[flovname]);
        if (!fls->contains(name)) fls->lovAdd(name, name);
    }

    return true;

}
// Issue #273's own follow-up: remembers the name of the last successfully
// loaded/saved configuration in LAST_CONFIGURATION_FILE (controller.h),
// so a server started without --configuration can pick this up on its
// own (see ost.cpp's own main()) instead of starting with nothing loaded
// every time. Best-effort - a write failure is logged but never blocks
// the load/save itself, which already succeeded by the time this runs.
void Controller::rememberLastConfiguration(const QString &pConf)
{
    QFile f(LAST_CONFIGURATION_FILE);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        logError("Could not write %1", {LAST_CONFIGURATION_FILE});
        return;
    }
    f.write(pConf.toUtf8());
    f.close();
}
void Controller::loadConf(const QString &pConf)
{
    QVariantMap result;
    OST::LovString* l = static_cast<OST::LovString*>(getControllerLovs()["availableconfs"]);
    l->lovClear();

    // List every known configuration regardless of whether pConf itself
    // resolves below, so a missing startup configuration doesn't leave
    // availableconfs empty.
    QVariantMap confs;
    dbmanager->getDbConfigurations(confs);
    for(QVariantMap::const_iterator iter = confs.begin(); iter != confs.end(); ++iter)
    {
        l->lovAdd(iter.key(), iter.key());
    }
    updateControllerData("availableconfs", QVariant(confs));

    if (!dbmanager->getDbConfiguration(pConf, result))
    {
        logError("Load configuration %1 failed", {pConf});
        return;
    }
    if (result.size() == 0)
    {
        // An empty result here means either "no such configuration" or a
        // legitimate configuration with no modules yet (createConfiguration()) -
        // tell them apart via availableconfs' own existence check rather
        // than refusing to load every empty configuration.
        QVariantList names;
        dbmanager->getDbConfigurations(names);
        bool exists = false;
        for (const QVariant &v : names)
            if (v.toString() == pConf) { exists = true; break; }
        if (!exists)
        {
            logError("Configuration %1 not found", {pConf});
            return;
        }
    }
    for(QVariantMap::const_iterator iter = result.begin(); iter != result.end(); ++iter)
    {
        QVariantMap line = iter.value().toMap();
        QString namewithoutblanks = iter.key();
        namewithoutblanks.replace(" ", "");
        loadModule(line["moduletype"].toString(), iter.key(), line["profilename"].toString(),
                   line["globaloptic"].toString(), line["globaldevices"].toString(), line["globallocation"].toString());
    }
    logInfo("Load configuration %1 sucessfull", {pConf});

    QVariantMap setups;
    dbmanager->getConfigurationSetups(setups);
    const QString equipment = setups.value(pConf).toMap().value("equipment").toString();
    if (!equipment.isEmpty())
        startEquipment(equipment);
    else
        mLogger->warning("Configuration " + pConf + " has no equipment set: no INDI driver started");

    updateControllerData("currentconf", QVariant(pConf));
    rememberLastConfiguration(pConf);
}
// pSetup is the optional "setup" of a CS message: { equipment }
// (CONFIGURATIONSETUPS, issue #365). Without an equipment the saved setup
// of pConf, if any, is kept as is.
void Controller::saveConf(const QString &pConf, const QVariantMap &pSetup)
{
    OST::LovString* l = static_cast<OST::LovString*>(getControllerLovs()["availableconfs"]);
    l->lovClear();
    QVariantMap ms, result;
    QList<Basemodule *> mods = findChildren<Basemodule *>(QString(), Qt::FindChildrenRecursively);
    for (Basemodule *m : mods)
    {
        if (m->getModuleName() != "GlobalDatastore")
        {
            QVariantMap n;
            n["label"] = m->getModuleLabel();
            n["profile"] = m->getCurrentProfile();
            n["type"] = m->getClassName();
            // Carries forward whatever named optic/equipment rig/location
            // this module is currently assigned to (ML's own globaloptic/
            // globaldevices/globallocation, or set later from the
            // module's own panel) - without this, saving the current
            // session as a configuration would silently wipe them out on
            // the next loadConf().
            if (IndiModule *indiMod = qobject_cast<IndiModule *>(m))
            {
                const QVariantMap assignments = indiMod->currentGlobalAssignments();
                n["globaloptic"] = assignments["globaloptic"];
                n["globaldevices"] = assignments["globaldevices"];
                n["globallocation"] = assignments["globallocation"];
            }
            ms[m->getModuleName()] = n;
        }
    }
    if (!dbmanager->saveDbConfiguration(pConf, ms))
    {
        logError("Save configuration %1 failed", {pConf});
        return;
    }
    logInfo("Save configuration %1 sucessfull", {pConf});

    const QString equipment = pSetup["equipment"].toString().trimmed();
    if (!equipment.isEmpty())
    {
        if (!dbmanager->saveConfigurationSetup(pConf, equipment))
            logError("Save configuration setup %1 failed", {pConf});
        publishConfigurationSetups();
    }

    updateControllerData("currentconf", QVariant(pConf));
    rememberLastConfiguration(pConf);
    QVariantMap confs;
    dbmanager->getDbConfigurations(confs);
    for(QVariantMap::const_iterator iter = confs.begin(); iter != confs.end(); ++iter)
    {
        l->lovAdd(iter.key(), iter.key());
    }
    updateControllerData("availableconfs", QVariant(confs));
}
// Shared availableconfs refresh (lovClear/lovAdd/updateControllerData),
// same pattern loadConf()/saveConf()/deleteConfiguration() repeat inline -
// factored out for the three methods below, which only ever touch the
// module list, never INDI drivers/currentconf, so they have no reason to
// duplicate the rest of that inline pattern too.
void Controller::refreshAvailableConfigurations()
{
    OST::LovString* l = static_cast<OST::LovString*>(getControllerLovs()["availableconfs"]);
    l->lovClear();
    QVariantMap confs;
    dbmanager->getDbConfigurations(confs);
    for (QVariantMap::const_iterator iter = confs.begin(); iter != confs.end(); ++iter)
        l->lovAdd(iter.key(), iter.key());
    updateControllerData("availableconfs", QVariant(confs));
}
// Creates pConf as a stored configuration with an empty module list -
// unlike saveConf(), which always snapshots whatever is currently loaded,
// this writes a blank record directly so a configuration can be built up
// from scratch (addConfigurationModule() below) without disturbing
// whatever else may be running right now. Refuses to overwrite an
// existing configuration.
void Controller::createConfiguration(const QString &pConf, const QVariantMap &pSetup)
{
    QVariantList existing;
    dbmanager->getDbConfigurations(existing);
    // Not QVariantList::contains(): existing's entries are QByteArray
    // (DBManager's own convention throughout this file), pConf is a
    // QString - comparing the two as QVariants is not reliable.
    for (const QVariant &v : existing)
    {
        if (v.toString() != pConf) continue;
        logError("Configuration %1 already exists", {pConf});
        return;
    }
    // A configuration with no modules has no row of its own in
    // CONFIGURATIONS (saveDbConfiguration() with an empty map only ever
    // deletes); CONFIGURATIONSETUPS is the sole place its name would be
    // recorded, and getDbConfigurations() (both overloads) only looks
    // there for a config with no modules - so without an equipment, this
    // call would create nothing a client could ever see again.
    const QString equipment = pSetup["equipment"].toString().trimmed();
    if (equipment.isEmpty())
    {
        logError("Create configuration %1 failed: an equipment is required for an empty configuration", {pConf});
        return;
    }
    if (!dbmanager->saveConfigurationSetup(pConf, equipment))
    {
        logError("Save configuration setup %1 failed", {pConf});
        return;
    }
    publishConfigurationSetups();
    logInfo("Created empty configuration %1", {pConf});
    refreshAvailableConfigurations();
}
// Updates the equipment/optics setup of an existing stored configuration,
// independently of its module list and of whatever is currently loaded
// live - e.g. switching which rig a configuration built before equipment
// rigs existed should start.
void Controller::updateConfigurationSetup(const QString &pConf, const QVariantMap &pSetup)
{
    const QString equipment = pSetup["equipment"].toString().trimmed();
    if (equipment.isEmpty())
    {
        logError("Update configuration setup %1 failed: an equipment is required", {pConf});
        return;
    }
    if (!dbmanager->saveConfigurationSetup(pConf, equipment))
    {
        logError("Save configuration setup %1 failed", {pConf});
        return;
    }
    publishConfigurationSetups();
    logInfo("Configuration %1: updated setup", {pConf});
}
// pConf's module map, reshaped to what saveDbConfiguration() expects
// ({label,type,profile} per entry, keyed by label) from what
// getDbConfiguration() actually returns ({moduletype,profilename} per
// entry) - the two disagree because getDbConfiguration()'s own shape only
// ever used to feed loadConf()'s loadModule() calls directly, never a
// write-back, until addConfigurationModule()/removeConfigurationModule()
// below needed one.
QVariantMap Controller::configurationModules(const QString &pConf)
{
    QVariantMap stored, modules;
    dbmanager->getDbConfiguration(pConf, stored);
    for (QVariantMap::const_iterator it = stored.begin(); it != stored.end(); ++it)
    {
        QVariantMap line = it.value().toMap();
        QVariantMap entry;
        entry["label"] = it.key();
        entry["type"] = line["moduletype"];
        entry["profile"] = line["profilename"];
        entry["globaloptic"] = line["globaloptic"];
        entry["globaldevices"] = line["globaldevices"];
        entry["globallocation"] = line["globallocation"];
        modules[it.key()] = entry;
    }
    return modules;
}
// Adds or updates one module entry of a stored configuration directly -
// edits the saved record in place (keyed by pLabel), without loading
// pConf or touching whatever module instance is currently running under
// that same label elsewhere.
void Controller::addConfigurationModule(const QString &pConf, const QString &pLabel, const QString &pType, const QString &pProfile,
        const QString &pGlobalOptic, const QString &pGlobalDevices, const QString &pGlobalLocation)
{
    if (pLabel.isEmpty() || pType.isEmpty())
    {
        logError("Configuration module needs a label and a type");
        return;
    }
    QVariantMap modules = configurationModules(pConf);
    QVariantMap entry;
    entry["label"] = pLabel;
    entry["type"] = pType;
    entry["profile"] = pProfile;
    entry["globaloptic"] = pGlobalOptic;
    entry["globaldevices"] = pGlobalDevices;
    entry["globallocation"] = pGlobalLocation;
    modules[pLabel] = entry;
    if (!dbmanager->saveDbConfiguration(pConf, modules))
    {
        logError("Save configuration %1 failed", {pConf});
        return;
    }
    logInfo("Configuration %1: saved module %2 (%3)", {pConf, pLabel, pType});
    refreshAvailableConfigurations();
}
// Removes one module entry from a stored configuration, same
// edit-the-saved-record-directly reasoning as addConfigurationModule()
// above.
void Controller::removeConfigurationModule(const QString &pConf, const QString &pLabel)
{
    QVariantMap modules = configurationModules(pConf);
    if (!modules.contains(pLabel))
    {
        logError("Configuration %1 has no module %2", {pConf, pLabel});
        return;
    }
    modules.remove(pLabel);
    if (!dbmanager->saveDbConfiguration(pConf, modules))
    {
        logError("Save configuration %1 failed", {pConf});
        return;
    }
    logInfo("Configuration %1: removed module %2", {pConf, pLabel});
    refreshAvailableConfigurations();
}
// Removes a saved configuration (module list + setup) from the DB and
// republishes availableconfs, same refresh as loadConf()/saveConf(). Does
// not touch whatever is currently loaded/running - only the saved record
// disappears. Clears currentconf if it was pointing at the configuration
// just deleted.
void Controller::deleteConfiguration(const QString &pConf)
{
    if (!dbmanager->deleteDbConfiguration(pConf))
    {
        logError("Delete configuration %1 failed", {pConf});
        return;
    }
    if (!dbmanager->deleteConfigurationSetup(pConf))
        logError("Delete configuration setup %1 failed", {pConf});
    publishConfigurationSetups();

    logInfo("Deleted configuration %1", {pConf});

    if (mControllerData["currentconf"].toString() == pConf)
        updateControllerData("currentconf", QVariant(QString("")));

    OST::LovString* l = static_cast<OST::LovString*>(getControllerLovs()["availableconfs"]);
    l->lovClear();
    QVariantMap confs;
    dbmanager->getDbConfigurations(confs);
    for (QVariantMap::const_iterator iter = confs.begin(); iter != confs.end(); ++iter)
        l->lovAdd(iter.key(), iter.key());
    updateControllerData("availableconfs", QVariant(confs));
}
// controllerdata.configurationsetups: configuration name -> { equipment }
// (CONFIGURATIONSETUPS) - also what loadConf() reads to know which
// equipment rig to start.
void Controller::publishConfigurationSetups()
{
    QVariantMap setups;
    dbmanager->getConfigurationSetups(setups);
    updateControllerData("configurationsetups", QVariant(setups));
}

bool Controller::createControllerLov(const QString &lovName, OST::LovBase* pLov)
{
    if (mControllerLovs.contains(lovName))
    {
        logError("createControllerLov - lov %1 already exists", {lovName});
        return false;
    }
    pLov->setKey(lovName);
    mControllerLovs[lovName] = pLov;
    connect(mControllerLovs[lovName], &OST::LovBase::lovChanged, this, &Controller::onControllerLovChanged);
    wshandler->onControllerEvent(OST::EvType::lc, QString(), QString(), pLov);
    return true;
}

bool Controller::deleteControllerLov(const QString &lovName)
{
    if (!mControllerLovs.contains(lovName))
    {
        logError("deleteControllerLov - lov %1 not found", {lovName});
        return false;
    }
    OST::LovBase* pLov = mControllerLovs[lovName];
    disconnect(pLov, &OST::LovBase::lovChanged, this, &Controller::onControllerLovChanged);
    mControllerLovs.remove(lovName);
    wshandler->onControllerEvent(OST::EvType::ld, lovName, QString(), nullptr);
    delete pLov;
    return true;
}

// Builds/refreshes one "profiles-<Type>" controller lov per key of `r`
// (the same QVariantMap already used for controllerdata.profiles, see both
// call sites) — <Type> keeps the exact case DBManager::getDbProfiles()
// returns (the module class name), matching every real listOfValues
// reference (e.g. sequencer.json's "profiles-Focus") and Rooster's own
// rebuildGlobalLovs(). Previously never implemented server-side at all —
// controllerdata.profiles carried the data, but no client-facing lov
// exposed it generically.
void Controller::updateProfilesLovs(const QVariantMap &r)
{
    for (QVariantMap::const_iterator iter = r.begin(); iter != r.end(); ++iter)
    {
        QString lovname = "profiles-" + iter.key();
        if (!mControllerLovs.contains(lovname))
        {
            OST::LovString* ls = new OST::LovString(lovname);
            createControllerLov(lovname, ls);
        }
        OST::LovString* ls = static_cast<OST::LovString*>(mControllerLovs[lovname]);
        ls->lovClear();
        for (const QVariant &name : iter.value().toList())
        {
            ls->lovAdd(name.toString(), name.toString());
        }
    }
}

void Controller::onControllerLovChanged()
{
    OST::LovBase* lov = qobject_cast<OST::LovBase*>(sender());
    wshandler->onControllerEvent(OST::EvType::lu, QString(), QString(), lov);
}

void Controller::onModuleEvent(OST::EvType evt, QVariant data, OST::ElementBase* elt, OST::PropertyBase* prp,
                               OST::LovBase* lov,
                               Datastore* mod)

{

    /* refresh global profiles data when a module gives en profile event */
    if (evt == OST::EvType::fs)
    {
        QVariantMap r;
        dbmanager->getDbProfiles(r);
        updateControllerData("profiles", r);
        updateProfilesLovs(r);
    }

    /* dispatch event to other modules */
    QString m, p, e;
    int line = 0;
    QJsonValue v;
    if (mod) m = mod->getModuleName();
    if (prp) p = prp->key();
    if (elt) e = elt->key();
    // gc/gu/gd all carry a real line index in data (propertymulti.cpp);
    // gr (grid reset) doesn't - it emits an invalid QVariant, not a line.
    if (evt == OST::EvType::gc || evt == OST::EvType::gu || evt == OST::EvType::gd)
    {
        line = data.toInt();
    }

    switch (evt)
    {
        case OST::EvType::dm: // "dm-delete/remove module"
        {
            v = m;
            break;
        }
        case OST::EvType::ps: // "ps-only property state"
        {
            v = static_cast<int>(prp->state());
            break;
        }
        case OST::EvType::dp: // "dp-delete/remove property"
        {
            p = data.toString();
            break;
        }
        case OST::EvType::de: // "de-delete/remove element"
        case OST::EvType::ee: // "ee"
        case OST::EvType::gc: // "gc-grid new line "
        case OST::EvType::gu: // "gu-grid update line"
        case OST::EvType::gd: // "gd-grid delete line"
        case OST::EvType::gr: // "gr-grid reset"
        case OST::EvType::aa: // "aa-dump all data"
        case OST::EvType::ev: // "ev-set one element value/min/max/format "
        case OST::EvType::el: // "el-one element's own local lov changed"
        case OST::EvType::ap: // "ap-dump all property data"
        case OST::EvType::ea: // "ea"
        {
            OST::PropertyJsonDumper d(evt, data, elt, prp);
            OST::PropertyMulti* storedPrp = mod->getStore().value(prp->key());
            if (storedPrp) storedPrp->accept(&d);
            v = d.getResult();
            break;
        }
        case OST::EvType::zz: // "zz-no dump"
        case OST::EvType::av: // "av-dump profile data"
        case OST::EvType::lc: // "lc-lov create"
        case OST::EvType::lu: // "lu-lov update"
        case OST::EvType::ld: // "ld-lov delete"
        case OST::EvType::am: // "am-add module"
        case OST::EvType::fs: // "fs-profile saved"
        case OST::EvType::fl: // "fl-profile loaded"
        case OST::EvType::fc: // "fc-profile changed"
        case OST::EvType::uc: // "uc-update controller data"
        case OST::EvType::qa: // "qa-query answer"
        {
            v = OST::ModuleJsonDumper(evt, data, elt, prp, lov, static_cast<Basemodule*>(mod));
            break;
        }
        default:
        {
            v = OST::ModuleJsonDumper(evt, data, elt, prp, lov, static_cast<Basemodule*>(mod));
        }
    };

    emit otherModuleEvent(evt, m, p, e, v, line);
}
void Controller::OnClientEvent(OST::ExtEvent event, QWebSocket* client, QString clientgrant)
{
    if (event.ev == OST::ExtEvType::DU || event.ev == OST::ExtEvType::IL  || event.ev == OST::ExtEvType::LO )
    {
        wshandler->sendJsonMessage(getModulesDump(clientgrant, wshandler->getClientLanguage(client)), client);
    }
    if (event.ev == OST::ExtEvType::XX )
    {
        QJsonObject o;
        o[EvToString(OST::EvType::xx)] = QJsonObject();
        wshandler->sendJsonMessage(o, client);
    }

}

void Controller::onExternalEvent(OST::ExtEvent event)
{
    switch (event.ev)
    {
        case OST::ExtEvType::ZZ:
        case OST::ExtEvType::DU:
        case OST::ExtEvType::LO:
        case OST::ExtEvType::IL:
        {
            logError("Controller::onExternalEvent - invalid event here - %1", {OST::ExtEvToString(event.ev)});
            return;
        }
        case OST::ExtEvType::CS:
        {
            saveConf(event.data["name"].toString(), event.data["setup"].toObject().toVariantMap());
            return;
        }
        case OST::ExtEvType::CL:
        {
            loadConf(event.data["name"].toString());
            return;
        }
        case OST::ExtEvType::CD:
        {
            deleteConfiguration(event.data["name"].toString());
            return;
        }
        case OST::ExtEvType::CE:
        {
            createConfiguration(event.data["name"].toString(), event.data["setup"].toObject().toVariantMap());
            return;
        }
        case OST::ExtEvType::CA:
        {
            addConfigurationModule(event.data["name"].toString(), event.data["label"].toString(),
                                    event.data["type"].toString(), event.data["profile"].toString(),
                                    event.data["globaloptic"].toString(), event.data["globaldevices"].toString(),
                                    event.data["globallocation"].toString());
            return;
        }
        case OST::ExtEvType::CK:
        {
            removeConfigurationModule(event.data["name"].toString(), event.data["label"].toString());
            return;
        }
        case OST::ExtEvType::CU:
        {
            updateConfigurationSetup(event.data["name"].toString(), event.data["setup"].toObject().toVariantMap());
            return;
        }
        case OST::ExtEvType::ML:
        {
            // globaloptic/globaldevices/globallocation (all optional):
            // same shape as the setup wizard's own one-shot "create and
            // wire up" step, for a plain ML load - see loadModule()'s own
            // comment on how each is applied.
            loadModule(event.data["lib"].toString(), event.data["label"].toString(), event.data["profile"].toString(),
                       event.data["globaloptic"].toString(), event.data["globaldevices"].toString(), event.data["globallocation"].toString());
            return;
        }
        case OST::ExtEvType::MK:
        {
            QList<Basemodule *> mods = findChildren<Basemodule *>(QString(), Qt::FindChildrenRecursively);
            QString n =  event.data["name"].toString();
            if (n == mGlobalDatastore->getModuleName())
            {
                logError("GlobalDatastore cannot be killed", {});
                return;
            }
            for (Basemodule *m : mods)
            {
                if (m->getModuleName() == n)
                {
                    // Module TYPE (library name), not infos.template - see
                    // the matching note in loadModule() above.
                    QString lovname = "loadedModules-" + m->getClassName().toLower();
                    if (mControllerLovs.contains(lovname))
                    {
                        OST::LovString* ls = static_cast<OST::LovString*>(mControllerLovs[lovname]);
                        if (ls->contains(n)) ls->lovDel(n);
                    }
                    for (const QString &family : m->getFamilies())
                    {
                        QString flovname = "loadedFamilies-" + family;
                        if (mControllerLovs.contains(flovname))
                        {
                            OST::LovString* fls = static_cast<OST::LovString*>(mControllerLovs[flovname]);
                            if (fls->contains(n)) fls->lovDel(n);
                        }
                    }
                    m->killMe();
                };
            }


            return;

        }
        case OST::ExtEvType::FS:
        {
            if (!event.data.contains("folder"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            QFileInfo requestedInfo(_webroot + event.data["folder"].toString());
            if (!requestedInfo.isDir())
            {
                logError("Controller::onExternalEvent - folder %1 does not exist", {event.data["folder"].toString()});
                return;
            }
            QString canonicalWebroot = QFileInfo(_webroot).canonicalFilePath();
            QString canonicalRequested = requestedInfo.canonicalFilePath();
            if (canonicalRequested != canonicalWebroot && !canonicalRequested.startsWith(canonicalWebroot + "/"))
            {
                logError("Controller::onExternalEvent - folder %1 is outside the webroot", {event.data["folder"].toString()});
                return;
            }
            // The webroot itself stays watched permanently (folder tree
            // visibility is global, see OnFileWatcherEvent) - only the
            // previously selected folder's own watch, if different, is
            // swapped out for the newly selected one.
            if (mSelectedFolder != canonicalWebroot && mFileWatcher.directories().contains(mSelectedFolder))
            {
                mFileWatcher.removePath(mSelectedFolder);
            }
            if (canonicalRequested != canonicalWebroot && !mFileWatcher.directories().contains(canonicalRequested))
            {
                mFileWatcher.addPath(canonicalRequested);
            }
            selectFolder(canonicalRequested);
            return;
        }
        case OST::ExtEvType::YA:
        {
            startIndi();
            return;
        }
        case OST::ExtEvType::YZ:
        {
            stopIndi();
            return;
        }
        case OST::ExtEvType::YL:
        {
            if (!event.data.contains("driver"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            startIndiDriver(event.data["driver"].toString());
            return;
        }
        case OST::ExtEvType::YS:
        {
            if (!event.data.contains("driver"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            stopIndiDriver(event.data["driver"].toString());
            return;
        }
        case OST::ExtEvType::YR:
        {
            if (!event.data.contains("driver"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            reloadIndiDriver(event.data["driver"].toString());
            return;
        }
        case OST::ExtEvType::YC:
        {
            if (!event.data.contains("driver"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            connectIndiDriver(event.data["driver"].toString());
            return;
        }
        case OST::ExtEvType::YD:
        {
            if (!event.data.contains("driver"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            disconnectIndiDriver(event.data["driver"].toString());
            return;
        }
        case OST::ExtEvType::YT:
        {
            if (!event.data.contains("pid"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            killIndiProcess(static_cast<qint64>(event.data["pid"].toDouble()));
            return;
        }
        case OST::ExtEvType::YX:
        {
            startAndScan();
            return;
        }
        case OST::ExtEvType::YQ:
        {
            updateControllerData("serialdevices", scanSerialDevices());
            return;
        }
        case OST::ExtEvType::YW:
        {
            if (!event.data.contains("key") || !event.data.contains("port") || !event.data.contains("binary"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            pairSerialDevice(event.data["key"].toString(), event.data["port"].toString(), event.data["binary"].toString());
            return;
        }
        case OST::ExtEvType::YV:
        {
            if (!event.data.contains("key"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            unpairSerialDevice(event.data["key"].toString());
            return;
        }
        case OST::ExtEvType::YE:
        case OST::ExtEvType::YF:
        {
            if (!event.data.contains("name"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            if (event.ev == OST::ExtEvType::YE)
                startEquipment(event.data["name"].toString());
            else
                stopEquipment(event.data["name"].toString());
            return;
        }
        case OST::ExtEvType::MR:
        {
            checkModules(true);
            updateControllerData("libraries", _availableModuleLibs);
            return;
        }
        case OST::ExtEvType::FA:
        {
            if (!event.data.contains("item") || !event.data.contains("selected"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            toggleSelectedItem(event.data["item"].toString(), event.data["selected"].toBool());
            return;
        }
        case OST::ExtEvType::FC:
        {
            clearSelection();
            return;
        }
        case OST::ExtEvType::FZ:
        {
            startZipExport();
            return;
        }
        case OST::ExtEvType::LP:
        {
            if (!event.data.contains("sources") || !event.data["sources"].isArray())
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            QStringList sources;
            for (const QJsonValue &v : event.data["sources"].toArray()) sources.append(v.toString());
            purgeLogs(sources);
            return;
        }
        default:
        {
            if (!event.data.contains("m"))
            {
                logError("Controller::onExternalEvent - invalid event data content - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            if (event.data["m"].toObject().size() != 1)
            {
                logError("Controller::onExternalEvent - invalid event data size - %1", {OST::ExtEvToString(event.ev)});
                return;
            };
            QList<Basemodule *> mods = findChildren<Basemodule *>(QString(), Qt::FindChildrenRecursively);
            bool r = false;
            for (Basemodule *m : mods)
            {
                if (m->getModuleName() == event.data["m"].toObject().begin().key()) r = true;
            }
            if (!r)
            {
                logError("Controller::onExternalEvent - unknown module - %1", {event.data["m"].toObject().begin().key()});
                return;
            };
        }

    }

    /* basic data validity checks below */
    QString mod = event.data["m"].toObject().begin().key();
    QJsonObject o = event.data["m"].toObject()[mod].toObject();
    QJsonObject p, e;
    event.line = -1;

    /* data must contain a unique "p" key for these */
    if (event.ev == OST::ExtEvType::SV || event.ev == OST::ExtEvType::SA || event.ev == OST::ExtEvType::GC
            || event.ev == OST::ExtEvType::I1 || event.ev == OST::ExtEvType::I2 || event.ev == OST::ExtEvType::I3
            || event.ev == OST::ExtEvType::I4 || event.ev == OST::ExtEvType::J1 || event.ev == OST::ExtEvType::J2
            || event.ev == OST::ExtEvType::GU || event.ev == OST::ExtEvType::GF || event.ev == OST::ExtEvType::GD
            || event.ev == OST::ExtEvType::GR || event.ev == OST::ExtEvType::GH || event.ev == OST::ExtEvType::GB)
    {
        if (!o.contains("p"))
        {
            logError("Controller::onExternalEvent - invalid event data content - data must contain a 'p' key %1", {OST::ExtEvToString(event.ev)});
            return;
        }
        p = o["p"].toObject();
        if (o["p"].toObject().size() != 1)
        {
            logError("Controller::onExternalEvent - invalid event data content - 'p' key must be unique %1", {OST::ExtEvToString(event.ev)});
            return;
        }
        event.prpkey = o["p"].toObject().begin().key();
    }

    /* data must contain a "e" key for these */
    if (event.ev == OST::ExtEvType::SV || event.ev == OST::ExtEvType::SA || event.ev == OST::ExtEvType::GC
            || event.ev == OST::ExtEvType::J1 || event.ev == OST::ExtEvType::J2
            || event.ev == OST::ExtEvType::GU)
    {
        if (!p[event.prpkey].toObject().contains("e"))
        {
            logError("Controller::onExternalEvent - invalid event data content - data must contain a 'e' key %1", {OST::ExtEvToString(event.ev)});
            return;
        }
        e = p[event.prpkey].toObject()["e"].toObject();
    }

    /* "e" key must be unique for these */
    if (event.ev == OST::ExtEvType::SV || event.ev == OST::ExtEvType::J1 || event.ev == OST::ExtEvType::J2)
    {
        if (e.size() != 1)
        {
            logError("Controller::onExternalEvent - invalid event data content size - 'e' key must be unique %1", {OST::ExtEvToString(event.ev)});
            return;
        }
        event.eltkey = e.begin().key();
    }

    /* data must contain a "i" key for these */
    if (event.ev == OST::ExtEvType::GU || event.ev == OST::ExtEvType::GF || event.ev == OST::ExtEvType::GD
            || event.ev == OST::ExtEvType::GH || event.ev == OST::ExtEvType::GB)
    {
        if (!p[event.prpkey].toObject().contains("i"))
        {
            logError("Controller::onExternalEvent - invalid event data content - data must contain a 'i' key  %1", {OST::ExtEvToString(event.ev)});
            return;
        }
        event.line = p[event.prpkey].toObject()["i"].toInt();
    }

    /* checks ok : dispatch event only to targeted module */
    QList<Basemodule *> moduleinstances = findChildren<Basemodule *>(QString(), Qt::FindChildrenRecursively);
    for (Basemodule *moduleinstance : moduleinstances)
    {
        if (moduleinstance->getModuleName() == mod)
        {
            moduleinstance->onExternalEventRoot(event);
        }
    }



}

// Reading a library's description means loading the library and
// instantiating its module, so the descriptions are kept in the database
// (MODULELIBS, #257): a library is only loaded again when it is new, or its
// size, mtime or the server's version changed since - or when pRescan asks
// for every one of them (MR). Rows of libraries no longer found are removed.
void Controller::checkModules(bool pRescan)
{
    QVariantMap git = mControllerData["git"].toMap();
    QString ostversion = git["Githash"].toString() + " " + git["Gittag"].toString();
    QVariantMap known;
    dbmanager->getDbModuleLibs(known);
    QStringList found;
    _availableModuleLibs.clear();

    for(const QString &path : QCoreApplication::libraryPaths())
    {
        mLogger->info("Check available modules in " + path);
        QDir directory(path);
        directory.setFilter(QDir::Files);
        directory.setNameFilters(QStringList() << "libost*.so");
        QStringList libs = directory.entryList();
        for(QString lib : libs)
        {
            QFileInfo file(path + "/" + lib);
            QString tt = lib.replace(".so", "");
            if (!((tt == "libostmaincontrol" ) || (tt == "libostbasemodule" ) || (tt == "libostindimodule" ) || (tt == "libostimagequality" )))
            {
                qint64 mtime = file.lastModified().toMSecsSinceEpoch();
                QVariantMap line = known.value(file.filePath()).toMap();
                if (!pRescan && !line.isEmpty() && line["size"].toLongLong() == file.size()
                        && line["mtime"].toLongLong() == mtime && line["ostversion"].toString() == ostversion)
                {
                    _availableModuleLibs[tt] = line["infos"].toMap();
                    found.append(file.filePath());
                    mLogger->info("found library " + path + "/" + lib + " (known)") ;
                    continue;
                }

                QLibrary library(path + "/" + lib);
                if (!library.load())
                {
                    mLogger->info(lib + " " + library.errorString());
                }
                else
                {
                    typedef Basemodule *(*CreateModule)(QString, QString, QString, QVariantMap);
                    CreateModule createmodule = (CreateModule)library.resolve("initialize");


                    if (createmodule)
                    {
                        Basemodule *mod = createmodule(tt, tt, QString(), QVariantMap());
                        if (mod)
                        {
                            mod->setParent(this);
                            mod->setObjectName(lib);
                            QVariantMap info = mod->getModuleInfo();
                            _availableModuleLibs[tt] = info;
                            mLogger->info("found library " + path + "/" + lib) ;
                            delete mod;
                            dbmanager->setDbModuleLib(file.filePath(), file.size(), mtime, ostversion, info);
                            found.append(file.filePath());
                        }
                    }
                    else
                    {
                        mLogger->warning("Could not initialize module from the loaded library : " + lib);
                    }
                    // Only its description was needed: a module loaded for
                    // real loads its library again (loadModule()).
                    library.unload();
                }

            }


        }
    }

    for(QVariantMap::const_iterator iter = known.begin(); iter != known.end(); ++iter)
    {
        if (!found.contains(iter.key())) dbmanager->deleteDbModuleLib(iter.key());
    }

}
void Controller::checkIndiDrivers(void)
{
    const QString path = "/usr/share/indi";
    mLogger->info("Scanning INDI drivers in " + path);
    _indiDrivers.clear();

    QDir directory(path);
    if (!directory.exists())
    {
        mLogger->warning("INDI driver directory not found: " + path);
        return;
    }
    directory.setFilter(QDir::Files);
    directory.setNameFilters(QStringList() << "*.xml");

    // A catalog XML can be present while its driver binary is not (package
    // split, partial install). Look in PATH and next to indiserver, which
    // is where indiserver itself will look for it.
    QStringList indiserverDirs;
    const QString indiserverExe = QStandardPaths::findExecutable("indiserver");
    if (!indiserverExe.isEmpty())
        indiserverDirs << QFileInfo(indiserverExe).absolutePath();
    QHash<QString, bool> installedCache;
    auto isInstalled = [&](const QString & binary) -> bool
    {
        auto it = installedCache.constFind(binary);
        if (it != installedCache.constEnd()) return it.value();
        bool found = !QStandardPaths::findExecutable(binary).isEmpty()
                     || (!indiserverDirs.isEmpty()
                         && !QStandardPaths::findExecutable(binary, indiserverDirs).isEmpty());
        installedCache.insert(binary, found);
        return found;
    };

    for (const QString &fname : directory.entryList())
    {
        if (fname.contains("_sk"))
            continue;

        QFile file(path + "/" + fname);
        if (!file.open(QIODevice::ReadOnly))
        {
            mLogger->warning("Cannot open INDI driver file: " + fname);
            continue;
        }

        QDomDocument doc;
        QString errMsg;
        int errLine = 0;
        if (!doc.setContent(&file, &errMsg, &errLine))
        {
            mLogger->warning("XML parse error in " + fname + " line " + QString::number(errLine) + ": " + errMsg);
            file.close();
            continue;
        }
        file.close();

        QDomNodeList groups = doc.documentElement().elementsByTagName("devGroup");
        for (int i = 0; i < groups.count(); ++i)
        {
            QDomElement group = groups.at(i).toElement();
            QString family = group.attribute("group");

            QDomNodeList devices = group.elementsByTagName("device");
            for (int j = 0; j < devices.count(); ++j)
            {
                QDomElement device = devices.at(j).toElement();
                QString label    = device.attribute("label");
                QString skelAttr = device.attribute("skel");
                bool    mdpd     = (device.attribute("mdpd") == "true");

                QDomElement driverElt = device.firstChildElement("driver");
                if (driverElt.isNull()) continue;
                QString binary = driverElt.text().trimmed();

                if (label.isEmpty() || binary.isEmpty()) continue;

                QString skeleton;
                if (!skelAttr.isEmpty())
                    skeleton = skelAttr.startsWith("/") ? skelAttr : path + "/" + skelAttr;

                IndiDriverInfo info;
                info.label    = label;
                info.binary   = binary;
                info.family   = family;
                info.skeleton = skeleton;
                info.mdpd     = mdpd;
                info.manufacturer = device.attribute("manufacturer");
                info.version      = device.firstChildElement("version").text().trimmed();
                info.installed    = isInstalled(binary);
                _indiDrivers.append(info);
            }
        }
    }

    std::sort(_indiDrivers.begin(), _indiDrivers.end(),
              [](const IndiDriverInfo & a, const IndiDriverInfo & b)
    {
        return a.label < b.label;
    });

    mLogger->info("Found " + QString::number(_indiDrivers.size()) + " INDI drivers");
}
QVariantList Controller::scanUsbDevices() const
{
    auto readSysFile = [](const QString & path) -> QString
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return QString();
        return QString(f.readAll()).trimmed();
    };

    QDir usbDir("/sys/bus/usb/devices");
    const QStringList entries = usbDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QVariantList usbDevices;
    for (const QString &entry : entries)
    {
        // Interface sub-entries look like "1-1:1.0" - only whole devices
        // (plain bus-port paths, or "usbN" for a root hub) have a speed.
        if (entry.contains(':')) continue;

        const QString base = "/sys/bus/usb/devices/" + entry;
        const QString speedStr = readSysFile(base + "/speed");
        if (speedStr.isEmpty()) continue;

        const double speedMbps = speedStr.toDouble();
        QString speedLabel;
        if (speedMbps >= 10000)     speedLabel = "USB 3.1 Gen2+ (10+ Gbps)";
        else if (speedMbps >= 5000) speedLabel = "USB 3.0 (5 Gbps)";
        else if (speedMbps >= 480)  speedLabel = "USB 2.0 (480 Mbps)";
        else if (speedMbps >= 12)   speedLabel = "USB 1.1 (12 Mbps)";
        else                        speedLabel = "USB 1.0 (1.5 Mbps)";

        const QString manufacturer = readSysFile(base + "/manufacturer");
        const QString vendorId     = readSysFile(base + "/idVendor");
        const QString productId    = readSysFile(base + "/idProduct");
        QString product = readSysFile(base + "/product");
        if (product.isEmpty())
            product = "USB device " + vendorId + ":" + productId;

        QVariantMap dev;
        dev["port"]         = entry;
        dev["bus"]          = readSysFile(base + "/busnum");
        dev["vendorId"]     = vendorId;
        dev["productId"]    = productId;
        dev["manufacturer"] = manufacturer;
        dev["product"]      = product;
        dev["speedMbps"]    = speedMbps;
        dev["speed"]        = speedLabel;
        // idVendor, not manufacturer: the manufacturer string file is
        // often empty for a root hub, but the kernel's virtual root hub
        // devices always use its reserved vendor id 1d6b.
        dev["isRootHub"]    = (vendorId.compare("1d6b", Qt::CaseInsensitive) == 0);
        usbDevices.append(dev);
    }
    return usbDevices;
}
// One role (filter wheel, focuser, a whole camera line...) backed by a
// udev rules file that pins exact idVendor+idProduct pairs for it. These
// files ship with the vendor SDK package or indi-3rdparty/INDIGO's own
// udev-rules package and get updated by apt/dnf/pacman right along with
// the driver itself - reading them fresh at scan time means a new camera
// model or a new wheel/focuser PID is picked up the moment the package is
// upgraded, no OST release needed. Several candidate paths per role: the
// vendor's own file and indi-3rdparty's/INDIGO's equivalent duplicate the
// same pairs under different names depending on what got installed -
// first one found wins.
struct UdevRuleSource
{
    QStringList candidatePaths;
    QString binary;
};
static const QList<UdevRuleSource> KNOWN_UDEV_RULE_SOURCES =
{
    { { "/etc/udev/rules.d/eaf.rules", "/usr/lib/udev/rules.d/99-indigo_focuser_asi.rules" }, "indi_asi_focuser" },      // ZWO EAF
    { { "/etc/udev/rules.d/efw.rules", "/usr/lib/udev/rules.d/99-indigo_wheel_asi.rules" }, "indi_asi_wheel" },          // ZWO EFW
    { { "/etc/udev/rules.d/99-player_one_astronomy.rules", "/usr/lib/udev/rules.d/99-player_one_astronomy.rules" }, "indi_playerone_wheel" }, // PlayerOne wheel
    { { "/usr/lib/udev/rules.d/85-qhyccd.rules", "/etc/udev/rules.d/85-qhyccd.rules" }, "indi_qhy_ccd" },                // every QHY camera model, listed individually
};
// Vendors with no device-type split (every unit is a camera): fallback
// for a device whose exact idVendor+idProduct pair isn't pinned by any
// KNOWN_UDEV_RULE_SOURCES entry above, but the vendor itself is
// recognized (e.g. a ZWO camera model newer than this machine's installed
// asi.rules bothers to list, since that file only ever grants permissions
// at the vendor level). Deliberately not extended to QHY: several of its
// legacy models reuse generic USB-controller vendor ids (16c0 and
// friends, shared with unrelated hardware) - only exact pairs from
// 85-qhyccd.rules count as QHY, no safe vendor-wide default for it.
// Touptek is the exception to that rule: its cameras only ever report the
// generic Cypress ids 0547/04b4 and 99-toupcam.rules lists no product ids,
// so the vendor is the only handle there is. Those ids are shared with
// Touptek's OEM brands (Altair, Omegon, StarShootG...) and other Cypress
// based hardware: for those indi_toupcam_ccd simply finds no camera. Exact
// pairs above still win, so a QHY model pinned on 04b4 keeps its driver.
static const QMap<QString, QString> DEFAULT_VENDOR_BINARY =
{
    { "03c3", "indi_asi_ccd" },       // ZWO
    { "a0a0", "indi_playerone_ccd" }, // PlayerOne
    { "0547", "indi_toupcam_ccd" },   // Touptek (Cypress id)
    { "04b4", "indi_toupcam_ccd" },   // Touptek (Cypress id)
};
// Pulls every idVendor+idProduct pair appearing together on one line of a
// udev rules file (the format all the files above actually use) - a line
// with only idVendor (a bare permission grant, no specific product) isn't
// a device-identifying pair and is skipped.
static QList<QPair<QString, QString>> parseUdevVendorProductPairs(const QString &path)
{
    QList<QPair<QString, QString>> pairs;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return pairs;

    static const QRegularExpression vendorRe("ATTRS?\\{idVendor\\}==\"([0-9a-fA-F]{4})\"");
    static const QRegularExpression productRe("ATTRS?\\{idProduct\\}==\"([0-9a-fA-F]{4})\"");

    QTextStream in(&f);
    while (!in.atEnd())
    {
        const QString line = in.readLine();
        const auto vMatch = vendorRe.match(line);
        const auto pMatch = productRe.match(line);
        if (vMatch.hasMatch() && pMatch.hasMatch())
            pairs.append({ vMatch.captured(1).toLower(), pMatch.captured(1).toLower() });
    }
    return pairs;
}
void Controller::startAndScan()
{
    // vendorId:productId -> binary, sourced fresh from whichever of the
    // known udev rules files are actually installed right now.
    QMap<QString, QString> pairToBinary;
    for (const UdevRuleSource &src : KNOWN_UDEV_RULE_SOURCES)
    {
        for (const QString &path : src.candidatePaths)
        {
            if (!QFile::exists(path)) continue;
            for (const auto &pair : parseUdevVendorProductPairs(path))
                pairToBinary[pair.first + ":" + pair.second] = src.binary;
            break; // first installed candidate for this role wins
        }
    }

    // A vendor-wide default must not queue a driver whose package is
    // missing (e.g. a Cypress-based device on a box without libtoupcam).
    // A binary absent from the catalog altogether is still started.
    auto isDriverInstalled = [this](const QString & binary)
    {
        for (const IndiDriverInfo &info : _indiDrivers)
            if (info.binary == binary) return info.installed;
        return true;
    };

    // One binary per distinct device kind actually present, not one per
    // physical unit - two ASI cameras still only need indi_asi_ccd started
    // once, it enumerates every attached camera itself.
    QSet<QString> binariesToStart;
    for (const QVariant &v : scanUsbDevices())
    {
        const QVariantMap dev = v.toMap();
        const QString vendorId  = dev["vendorId"].toString().toLower();
        const QString productId = dev["productId"].toString().toLower();
        if (vendorId.isEmpty()) continue;

        const QString pairKey = vendorId + ":" + productId;
        if (pairToBinary.contains(pairKey))
        {
            mLogger->info("startAndScan: " + pairKey + " (" + dev["product"].toString() + ") matched udev rule -> " + pairToBinary[pairKey]);
            binariesToStart.insert(pairToBinary[pairKey]);
        }
        else if (DEFAULT_VENDOR_BINARY.contains(vendorId) && !isDriverInstalled(DEFAULT_VENDOR_BINARY[vendorId]))
        {
            mLogger->info("startAndScan: " + pairKey + " (" + dev["product"].toString() + ") vendor default " +
                          DEFAULT_VENDOR_BINARY[vendorId] + " not installed, skipped");
        }
        else if (DEFAULT_VENDOR_BINARY.contains(vendorId))
        {
            mLogger->info("startAndScan: " + pairKey + " (" + dev["product"].toString() + ") no specific product match, vendor default -> " +
                           DEFAULT_VENDOR_BINARY[vendorId]);
            binariesToStart.insert(DEFAULT_VENDOR_BINARY[vendorId]);
        }
        else
        {
            mLogger->info("startAndScan: " + pairKey + " (" + dev["product"].toString() + ") not a known vendor, skipped");
        }
    }

    // Tier 2: USB-serial adapters (focusers, etc.) that can't be told
    // apart from idVendor/idProduct alone - resolved here from whatever
    // pairing the user already confirmed once through pairSerialDevice(),
    // keyed the same way (see scanSerialDevices()).
    for (const QVariant &v : scanSerialDevices())
    {
        const QVariantMap dev = v.toMap();
        const QString binary = dev["knownBinary"].toString();
        if (binary.isEmpty()) continue;
        binariesToStart.insert(binary);
        // Read fresh every scan, not just at pairing time - /dev/ttyUSBx
        // can differ from one boot to the next even for the same
        // physical adapter.
        _pendingSerialPortByBinary[binary] = dev["devnode"].toString();
    }

    for (const QString &binary : binariesToStart)
        mLogger->info("startAndScan: starting " + binary);
    queueIndiDrivers(binariesToStart.values());
}

void Controller::queueIndiDrivers(const QStringList &pDrivers)
{
    for (const QString &binary : pDrivers)
        if (!binary.isEmpty() && !_indiStartQueue.contains(binary))
            _indiStartQueue.append(binary);
    processIndiStartQueue();
}

bool Controller::isMdpdBinary(const QString &pBinary) const
{
    // Same rule as startIndiDriver(): more than one catalog entry.
    return catalogEntriesForBinary(pBinary).size() > 1;
}

QList<IndiDriverInfo> Controller::catalogEntriesForBinary(const QString &pBinary) const
{
    QList<IndiDriverInfo> entries;
    for (const IndiDriverInfo &d : _indiDrivers)
        if (d.binary == pBinary) entries.append(d);
    return entries;
}

bool Controller::indiFifoWritable() const
{
    // The FIFO only opens for writing while indiserver reads it.
    const int fd = ::open(INDI_FIFO_PATH, O_WRONLY | O_NONBLOCK);
    if (fd < 0) return false;
    ::close(fd);
    return true;
}

void Controller::markIndiDriverRequested(const QString &pBinary, bool pNewStart)
{
    if (pNewStart)
    {
        // A new process: forget what the previous one did.
        _requestedIndiDrivers.insert(pBinary, QDateTime::currentDateTimeUtc());
        _exitedWarnedIndiDrivers.remove(pBinary);
        _runningSeenIndiDrivers.remove(pBinary);
    }
    else if (!_requestedIndiDrivers.contains(pBinary))
    {
        _requestedIndiDrivers.insert(pBinary, QDateTime::currentDateTimeUtc());
    }
}

void Controller::forgetIndiDriverRequest(const QString &pBinary)
{
    _requestedIndiDrivers.remove(pBinary);
    _exitedWarnedIndiDrivers.remove(pBinary);
    _runningSeenIndiDrivers.remove(pBinary);
}

void Controller::processIndiStartQueue()
{
    // startIndiDriver() can come back here (through the status update).
    // The outer loop already re-checks the queue on each pass.
    if (_processingIndiStartQueue) return;
    _processingIndiStartQueue = true;
    for (int i = 0; i < _indiStartQueue.size();)
    {
        const QString binary = _indiStartQueue.at(i);
        // startIndiDriver() refuses a second mdpd driver while one is still
        // waiting for its device: keep it queued. Other drivers can start.
        if (!_pendingMdpdBinaries.isEmpty() && isMdpdBinary(binary))
        {
            ++i;
            continue;
        }
        _indiStartQueue.removeAt(i);
        startIndiDriver(binary);
    }
    _processingIndiStartQueue = false;
}

void Controller::rememberDeviceDriver(const QString &pDevice, const QString &pBinary)
{
    if (pDevice.isEmpty() || pBinary.isEmpty() || _knownDeviceDrivers.value(pDevice) == pBinary) return;
    _knownDeviceDrivers.insert(pDevice, pBinary);
    QJsonObject known;
    for (auto it = _knownDeviceDrivers.constBegin(); it != _knownDeviceDrivers.constEnd(); ++it)
        known[it.key()] = it.value();
    if (!dbmanager->setDbProfile("indidevicedrivers", "default", known))
        mLogger->warning("Could not save the driver of device " + pDevice);
}

QString Controller::driverFromManufacturer(const QString &pDevice, const QString &pFamily) const
{
    QSet<QString> all, installed;
    for (const IndiDriverInfo &d : _indiDrivers)
    {
        if (d.manufacturer.isEmpty() || d.binary.isEmpty()) continue;
        if (!pFamily.isEmpty() && d.family != pFamily) continue;
        if (!pDevice.startsWith(d.manufacturer + " ", Qt::CaseInsensitive)) continue;
        all.insert(d.binary);
        if (d.installed) installed.insert(d.binary);
    }
    if (all.size() == 1) return *all.begin();
    if (installed.size() == 1) return *installed.begin();
    return QString();
}

QVariantList Controller::equipmentDevices(const QString &pName)
{
    QVariantList devices;
    if (pName.isEmpty()) return devices;
    const int size = mGlobalDatastore->getGridSize("equipments");
    for (int i = 0; i < size; i++)
    {
        if (mGlobalDatastore->getGridString("equipments", "name", i) != pName) continue;
        QVariantMap entry;
        entry["device"] = mGlobalDatastore->getGridString("equipments", "device", i);
        entry["role"] = mGlobalDatastore->getGridString("equipments", "role", i);
        devices.append(entry);
    }
    return devices;
}

QString Controller::resolveDeviceDriver(const QString &pDevice, const QString &pFamily)
{
    for (const IndiDriverInfo &d : _activeIndiDrivers)
        if (d.liveName == pDevice && !d.binary.isEmpty()) return d.binary;
    QString binary = _indiDeviceHealth.value(pDevice).driverExec;
    if (binary.isEmpty())
        binary = _knownDeviceDrivers.value(pDevice);
    if (binary.isEmpty())
    {
        const IndiDriverInfo *match = bestCatalogMatchForLiveName(pDevice);
        if (match) binary = match->binary;
    }
    if (binary.isEmpty())
        binary = driverFromManufacturer(pDevice, pFamily);
    return binary;
}

QStringList Controller::equipmentDrivers(const QVariantList &pEntries, QStringList &pDevices, QStringList &pUnresolved)
{
    QStringList drivers;
    auto add = [&drivers](const QString & binary)
    {
        if (!binary.isEmpty() && !drivers.contains(binary)) drivers.append(binary);
    };

    for (const QVariant &v : pEntries)
    {
        const QVariantMap entry = v.toMap();
        const QString device = entry.value("device").toString().trimmed();
        const QString role = entry.value("role").toString();
        if (device.isEmpty()) continue;

        // The "driver" pseudo-role replaces the old free-text "drivers"
        // column: its own device value already is the binary, resolved
        // for a device whose live name does not match its catalog label
        // (some mdpd drivers) while it is not on the bus.
        if (role == "driver")
        {
            add(device);
            continue;
        }
        if (pDevices.contains(device)) continue;
        pDevices.append(device);

        const QString binary = resolveDeviceDriver(device, EQUIPMENT_ROLE_FAMILY.value(role));
        if (binary.isEmpty())
            pUnresolved.append(device);
        else
            add(binary);
    }
    return drivers;
}

void Controller::startEquipment(const QString &pName)
{
    const QVariantList entries = equipmentDevices(pName);
    if (entries.isEmpty())
    {
        logError("Equipment %1 not found", {pName});
        return;
    }
    QStringList devices, unresolved;
    const QStringList drivers = equipmentDrivers(entries, devices, unresolved);

    // Release the drivers the previous rig used and this one does not need.
    // Also done when this rig is started again after its row changed.
    releaseDriversNotIn(drivers);

    _activeEquipment.name = pName;
    _activeEquipment.drivers = drivers;
    _activeEquipment.devices = devices;
    _activeEquipment.unresolved = unresolved;
    _activeEquipment.since = QDateTime::currentDateTimeUtc();
    publishActiveEquipment();

    for (const QString &device : unresolved)
        mLogger->warning("Equipment " + pName + ": no INDI driver found for device " + device
                         + ". Add its driver binary as its own row with role driver.");
    if (drivers.isEmpty())
    {
        mLogger->warning("Equipment " + pName + " has no device with a known INDI driver");
        return;
    }
    logInfo("Start equipment %1: %2", {pName, drivers.join(", ")});

    if (ensureIndiServer())
    {
        // startIndiDriver() only marks a driver for auto-connect when it
        // really starts it. Mark the drivers already running too, so their
        // devices are connected when they register (an orphaned
        // indiserver replays its devices after the reconnect).
        for (const QString &binary : drivers)
            if (!indiBinaryHasBusDevice(binary)) _pendingAutoConnectBinaries.insert(binary);
        queueIndiDrivers(drivers);
    }
    connectBusDevices(devices);
}

void Controller::releaseDriversNotIn(const QStringList &pDrivers)
{
    for (const QString &binary : _activeEquipment.drivers)
        if (!pDrivers.contains(binary)) releaseIndiDriver(binary);
}

bool Controller::ensureIndiServer()
{
    if (_indiserver == "N")
    {
        // indiserver is managed elsewhere: no FIFO to start drivers with.
        mLogger->warning("INDI server is not managed by OST: only devices already on the bus are connected");
        return false;
    }
    if (!indiFifoWritable()) startIndi();
    return true;
}

void Controller::connectBusDevices(const QStringList &pDevices)
{
    for (const QString &device : pDevices)
    {
        if (!_busIndiDevices.contains(device)) continue;
        const QString connection = _indiDeviceHealth.value(device).connection;
        if (connection == "connected" || connection == "connecting") continue;
        _indiBus->requestConnectDevice(device);
        mLogger->info("Sent connect command for device: " + device);
    }
}

void Controller::stopEquipment(const QString &pName)
{
    QStringList drivers;
    if (pName == _activeEquipment.name)
    {
        drivers = _activeEquipment.drivers;
    }
    else
    {
        // Not started by YE in this session (e.g. after an ostserver
        // restart): resolve its drivers from its rows.
        const QVariantList entries = equipmentDevices(pName);
        if (entries.isEmpty())
        {
            logError("Equipment %1 not found", {pName});
            return;
        }
        QStringList devices, unresolved;
        drivers = equipmentDrivers(entries, devices, unresolved);
        // Keep the drivers the started rig still uses.
        drivers.erase(std::remove_if(drivers.begin(), drivers.end(),
                                     [this](const QString & b) { return _activeEquipment.drivers.contains(b); }),
                      drivers.end());
    }
    logInfo("Stop equipment %1: %2", {pName, drivers.join(", ")});
    for (const QString &binary : drivers)
        releaseIndiDriver(binary);
    if (pName == _activeEquipment.name)
    {
        _activeEquipment.clear();
        publishActiveEquipment();
    }
}

void Controller::releaseIndiDriver(const QString &pBinary)
{
    _indiStartQueue.removeAll(pBinary);
    // indiserver managed elsewhere: no FIFO, disconnect the devices instead.
    if (_indiserver == "N") disconnectIndiDriver(pBinary);
    else stopIndiDriver(pBinary);
}

void Controller::publishActiveEquipment()
{
    const QVariantMap m = _activeEquipment.toVariant();
    if (!mControllerData.contains("activeequipment") || mControllerData.value("activeequipment").toMap() != m)
        updateControllerData("activeequipment", m);
}
QVariantList Controller::scanSerialDevices() const
{
    auto readSysFile = [](const QString & path) -> QString
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return QString();
        return QString(f.readAll()).trimmed();
    };

    QJsonObject pairings;
    dbmanager->getDbProfile("usbserialpairing", "default", pairings);

    QVariantList result;
    QDir ttyDir("/sys/class/tty");
    const QStringList entries = ttyDir.entryList(QStringList() << "ttyUSB*" << "ttyACM*", QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &ttyName : entries)
    {
        // ttyUSB0/device is a symlink into the USB interface node (e.g.
        // .../3-5/3-5:1.0) - idVendor/idProduct/serial live one level up,
        // on the actual device node, same tree scanUsbDevices() walks
        // from the other direction.
        QDir climb(QFileInfo("/sys/class/tty/" + ttyName + "/device").canonicalFilePath());
        QString vendorId, productId;
        for (int i = 0; i < 4 && !climb.path().isEmpty() && climb.path() != "/"; ++i)
        {
            vendorId = readSysFile(climb.filePath("idVendor"));
            if (!vendorId.isEmpty())
            {
                productId = readSysFile(climb.filePath("idProduct"));
                break;
            }
            climb.cdUp();
        }
        if (vendorId.isEmpty()) continue; // not a USB-backed tty

        const QString serial = readSysFile(climb.filePath("serial"));
        const QString manufacturer = readSysFile(climb.filePath("manufacturer"));
        QString product = readSysFile(climb.filePath("product"));
        if (product.isEmpty())
            product = "USB device " + vendorId + ":" + productId;

        // Stable pairing key: the adapter's own USB serial number when it
        // has one programmed, otherwise its physical bus/port path -
        // unlike /dev/ttyUSBx, neither shifts just because some other
        // device happened to enumerate first on this boot. A cheap
        // unbranded adapter with no programmed serial falls back to the
        // port, which does break if the cable moves to a different port.
        const QString pairingKey = serial.isEmpty() ? QFileInfo(climb.path()).fileName() : serial;

        QVariantMap dev;
        dev["devnode"]      = "/dev/" + ttyName;
        dev["vendorId"]     = vendorId;
        dev["productId"]    = productId;
        dev["manufacturer"] = manufacturer;
        dev["product"]      = product;
        dev["pairingKey"]   = pairingKey;
        dev["knownBinary"]  = pairings.value(pairingKey).toString(); // empty if never paired
        result.append(dev);
    }
    return result;
}
void Controller::pairSerialDevice(const QString &pKey, const QString &pPort, const QString &pBinary)
{
    if (pKey.isEmpty() || pPort.isEmpty() || pBinary.isEmpty())
    {
        mLogger->error("pairSerialDevice: empty key, port or binary");
        return;
    }

    QJsonObject pairings;
    dbmanager->getDbProfile("usbserialpairing", "default", pairings);
    pairings[pKey] = pBinary;
    dbmanager->setDbProfile("usbserialpairing", "default", pairings);

    mLogger->info("pairSerialDevice: paired " + pKey + " -> " + pBinary + " on " + pPort);
    _pendingSerialPortByBinary[pBinary] = pPort;
    startIndiDriver(pBinary);
}
void Controller::unpairSerialDevice(const QString &pKey)
{
    if (pKey.isEmpty())
    {
        mLogger->error("unpairSerialDevice: empty key");
        return;
    }

    QJsonObject pairings;
    dbmanager->getDbProfile("usbserialpairing", "default", pairings);
    if (!pairings.contains(pKey))
    {
        mLogger->warning("unpairSerialDevice: no pairing for " + pKey);
        return;
    }
    pairings.remove(pKey);
    dbmanager->setDbProfile("usbserialpairing", "default", pairings);

    // Same convention as deleteConfiguration(): only the saved record
    // goes away. A driver already started for this device, if any, keeps
    // running - stopping it is a separate, explicit action (the existing
    // stop button in the active drivers list), not implied by forgetting
    // the pairing.
    mLogger->info("unpairSerialDevice: removed pairing for " + pKey);
}
void Controller::processFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (exitStatus == QProcess::CrashExit)
        mLogger->error("indiserver crashed");
    else
        mLogger->warning("indiserver exited (code " + QString::number(exitCode) + ")");
    setIndiServerState(false);
}
// "Y" mode also carries live state: "U" once indiserver is actually
// running, "D" once it isn't. "N" mode is left untouched.
void Controller::setIndiServerState(bool running)
{
    if (_indiserver != "Y") return;
    updateControllerData("indiserver", QVariant(running ? QString("U") : QString("D")));
}
void Controller::processOutput()
{
    QString output = _process->readAllStandardOutput();
    //pMainControl->sendMainMessage("PROCESS LOG   : " + output);
}
void Controller::processError()
{
    QString output = _process->readAllStandardError();
    //pMainControl->sendMainError("PROCESS ERROR   : " + output);
}
void Controller::processIndiOutput()
{
    for (const QString &line : QString(_indiProcess->readAllStandardOutput()).split('\n'))
        if (!line.trimmed().isEmpty())
            mLogger->info("[indiserver] " + line.trimmed());
}
void Controller::processIndiError()
{
    for (const QString &line : QString(_indiProcess->readAllStandardError()).split('\n'))
    {
        QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) continue;
        // indiserver logs its own startup banner to stderr like everything
        // else it reports - not an actual error.
        if (trimmed.contains(": startup:"))
            mLogger->info("[indiserver] " + trimmed);
        else
            mLogger->warning("[indiserver] " + trimmed);
    }
}
// ---------- ZeroConf ----------

void Controller::startPublish()
{
    zeroConf.clearServiceTxtRecords();
    zeroConf.addServiceTxtRecord("OstServer", "Observatoire Sans Tete");
    zeroConf.startServicePublish(QHostInfo::localHostName().toUtf8(), "_ostserver_ws._tcp", "local", 9624);
}
void Controller::startIndi(void)
{
    // Clean up our own QProcess if still alive
    if (_indiProcess)
    {
        if (_indiProcess->state() != QProcess::NotRunning)
        {
            _indiProcess->kill();
            _indiProcess->waitForFinished(3000);
        }
        delete _indiProcess;
        _indiProcess = nullptr;
    }
    _indiPid = 0;

    // Check for an orphaned indiserver (ostserver crashed, indiserver survived)
    QProcess pgrep;
    pgrep.start("pgrep", {"-x", "indiserver"});
    pgrep.waitForFinished(1000);
    QString pidStr = pgrep.readAllStandardOutput().trimmed().split('\n').first();
    if (!pidStr.isEmpty())
    {
        int fd = ::open(INDI_FIFO_PATH, O_WRONLY | O_NONBLOCK);
        if (fd >= 0)
        {
            ::close(fd);
            _indiPid = pidStr.toInt();
            mLogger->info("Reusing orphaned indiserver (PID " + pidStr + ")");
            // No explicit enumeration call needed - connecting (or
            // retrying right away rather than waiting out
            // _indiBusRetryTimer's own 2s tick) makes every device
            // already registered on this orphan replay as a fresh
            // newDevice() for us, same as INDI defines for any client
            // that connects after devices already exist.
            if (!_indiBus->isServerConnected()) _indiBus->connectServer();
            setIndiServerState(true);
            return;
        }
        mLogger->warning("Orphaned indiserver found but FIFO unusable — restarting");
        ::kill(pidStr.toInt(), SIGKILL);
        QThread::msleep(300);
    }

    QProcess::execute("rm",    {"-f", INDI_FIFO_PATH});
    QProcess::execute("mkfifo", {INDI_FIFO_PATH});

    _indiProcess = new QProcess(this);
    connect(_indiProcess, &QProcess::readyReadStandardOutput, this, &Controller::processIndiOutput);
    connect(_indiProcess, &QProcess::readyReadStandardError,  this, &Controller::processIndiError);
    connect(_indiProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &Controller::processFinished);

    // -r 0: indiserver's own default (-r 10) silently respawns a killed
    // driver up to 10 times on its own, with a brand new PID each time -
    // confirmed live (issue #272/#273: "ghost drivers" that kept coming
    // back no matter what, including through the diagnostic taskmanager's
    // own kill button). OST wants to be the only thing deciding whether a
    // driver stays down; a clean FIFO "stop" was never affected by this
    // (indiserver only auto-restarts on an unexpected exit), only an
    // external kill was.
    _indiProcess->start("indiserver", {"-f", INDI_FIFO_PATH, "-m", "1000", "-r", "0"});

    if (!_indiProcess->waitForStarted(3000))
    {
        mLogger->error("indiserver failed to start");
        setIndiServerState(false);
        return;
    }
    _indiPid = _indiProcess->processId();
    mLogger->info("indiserver started (PID " + QString::number(_indiPid) + ")");
    setIndiServerState(true);

    bool fifoReady = false;
    for (int i = 0; i < 30 && !fifoReady; ++i)
    {
        QThread::msleep(100);
        int fd = ::open(INDI_FIFO_PATH, O_WRONLY | O_NONBLOCK);
        if (fd >= 0)
        {
            ::close(fd);
            fifoReady = true;
        }
    }
    if (!fifoReady)
        mLogger->warning("indiserver FIFO not ready after 3 seconds");
    else
        mLogger->info("indiserver FIFO ready");

    if (!_indiBus->isServerConnected()) _indiBus->connectServer();
}
void Controller::stopIndi(void)
{
    if (_indiBus->isServerConnected()) _indiBus->disconnectServer();

    if (_indiProcess && _indiProcess->state() != QProcess::NotRunning)
    {
        _indiProcess->kill();
        _indiProcess->waitForFinished(3000);
        mLogger->info("indiserver stopped");
    }
    else if (_indiPid > 0)
    {
        ::kill(_indiPid, SIGKILL);
        mLogger->info("Orphaned indiserver stopped (PID " + QString::number(_indiPid) + ")");
    }
    setIndiServerState(false);
    _indiPid = 0;
    _pendingMdpdBinaries.clear();
    _pendingAutoConnectBinaries.clear();
    _activeIndiDrivers.clear();
    _indiDeviceHealth.clear();
    _busIndiDevices.clear();
    _requestedIndiDrivers.clear();
    _exitedWarnedIndiDrivers.clear();
    _runningSeenIndiDrivers.clear();
    _indiStartQueue.clear();
    _activeEquipment.clear();
    publishActiveEquipment();
    updateControllerData("indiactivedrivers", QVariantList());
}
void Controller::startIndiDriver(const QString &pDriver)
{
    // issue #274: indiserver itself places zero guard against starting
    // the same binary twice - the two resulting processes register
    // under the same device name, indistinguishable from the protocol.
    // _activeIndiDrivers alone isn't enough to catch a repeat call for
    // an mdpd binary: its entry is only added once a device actually
    // registers on the bus (onIndiBusDeviceRegistered()), so a repeat
    // call landing in that window would pass this check and write
    // "start" to the FIFO again. _pendingMdpdBinaries covers exactly
    // that window.
    //
    // A placeholder (published at start, never on the bus) or a pending
    // mdpd entry is stale when no OS process runs the binary: the driver
    // died before it registered. Drop it so YL can start it again. The
    // grace delay covers the time between the FIFO write and the fork.
    static const int staleGraceSecs = 2;
    const QVariantList osProcesses = scanIndiOsProcesses();
    bool osRunning = false;
    for (const QVariant &p : osProcesses)
        if (p.toMap()["binary"].toString() == pDriver) { osRunning = true; break; }
    const QDateTime requestedAt = _requestedIndiDrivers.value(pDriver);
    const bool pastGrace = !requestedAt.isValid()
                           || requestedAt.secsTo(QDateTime::currentDateTimeUtc()) >= staleGraceSecs;
    if (!osRunning && pastGrace && !indiBinaryHasBusDevice(pDriver))
    {
        const qsizetype before = _activeIndiDrivers.size();
        _activeIndiDrivers.erase(
            std::remove_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                           [&](const IndiDriverInfo & d)
        {
            return d.binary == pDriver;
        }),
        _activeIndiDrivers.end());
        const bool wasPendingMdpd = _pendingMdpdBinaries.remove(pDriver);
        if (_activeIndiDrivers.size() != before || wasPendingMdpd)
        {
            mLogger->info("Dropped stale entry of driver that never registered: " + pDriver);
            if (_activeIndiDrivers.size() != before)
                updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
        }
    }

    if (_pendingMdpdBinaries.contains(pDriver) ||
            std::find_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                         [&](const IndiDriverInfo & d)
{
    return d.binary == pDriver;
}) != _activeIndiDrivers.end())
    {
        mLogger->info("Driver already active, skipping: " + pDriver);
        // Still wanted by OST: track it so an exit is reported.
        markIndiDriverRequested(pDriver, false);
        scheduleIndiDriverStatus();
        return;
    }

    // Reattaching to an orphaned indiserver (startIndi()) relies on the bus
    // replaying its already-registered devices once connected, but
    // startEquipment() runs right after and has no way to know that
    // from _activeIndiDrivers yet - the replay hasn't arrived, so the check
    // above sees nothing and lets this through. Confirmed live: restarting
    // ostserver while indiserver survived produced two live processes of
    // every configured driver, since indiserver itself never refuses a
    // second instance of the same binary. The OS process list doesn't
    // depend on that timing - check it directly.
    if (osRunning)
    {
        mLogger->info("Driver already running at OS level, skipping: " + pDriver);
        markIndiDriverRequested(pDriver, false);
        updateIndiDriverStatus(osProcesses);
        return;
    }

    int fd = ::open(INDI_FIFO_PATH, O_WRONLY | O_NONBLOCK);
    if (fd < 0)
    {
        mLogger->error("Cannot start driver " + pDriver + ": FIFO not available (" + QString::fromLocal8Bit(strerror(errno)) + ")");
        return;
    }
    QByteArray cmd = ("start " + pDriver + "\n").toLocal8Bit();
    ::write(fd, cmd.constData(), cmd.size());
    ::close(fd);
    mLogger->info("Sent start command for driver: " + pDriver);
    markIndiDriverRequested(pDriver, true);
    scheduleIndiDriverStatus();

    // issue #274 rethink: no fixed delay, no guessed timeout. The wizard
    // reported this as unreliable with real hardware on a slow link -
    // two independent indi_getprop snapshots (this auto-connect step and
    // the mdpd resolution below) used to race each other against a
    // 100ms/500ms guess, each with its own hard 2s window and no retry.
    // A slow real driver (confirmed with a ZWO ASI224MC deliberately kept
    // on USB2) could take longer than that to register, silently
    // dropping the connect attempt while the other query still listed it
    // as active. Now both wait on the same live event instead, however
    // long it actually takes.
    //
    // Non-mdpd: the live device name is already known (same string as
    // the catalog label), published right away, no need to wait for
    // anything just to identify it - but connecting still has to wait
    // for the device to actually register, same as mdpd below.
    QList<IndiDriverInfo> candidates;
    for (const IndiDriverInfo &d : _indiDrivers)
        if (d.binary == pDriver) candidates.append(d);

    if (candidates.isEmpty())
    {
        mLogger->warning("Started driver not found in XML registry: " + pDriver);
        return;
    }

    if (candidates.size() == 1)
    {
        IndiDriverInfo entry = candidates.first();
        entry.liveName = entry.label;
        _activeIndiDrivers.append(entry);
        updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
        _pendingAutoConnectBinaries.insert(pDriver);
        return;
    }

    // mdpd ("multiple devices per driver"): the same binary can register
    // several different catalog device entries - confirmed live:
    // indi_qhy.xml lists both "QHY CCD" and "Orion SSAG" for
    // indi_qhy_ccd. Which one it actually became is only known once it
    // shows up on the bus - see onIndiBusDeviceRegistered(). That
    // resolution has no correlation id to go on when the live name
    // doesn't match the catalog at all (onIndiBusDeviceRegistered()'s own
    // "genuinely ambiguous" fallback) - two mdpd binaries pending at once
    // would leave that case unable to tell them apart. Refuse a second
    // one rather than start a race it can't resolve; it's a short window
    // in practice (resolved the instant the first one's device appears).
    if (!_pendingMdpdBinaries.isEmpty())
    {
        mLogger->warning("Not starting " + pDriver + ": still waiting to resolve which device "
                          + *_pendingMdpdBinaries.begin() + " became - retry once that settles");
        return;
    }
    _pendingMdpdBinaries.insert(pDriver);
    _pendingMdpdSince = QDateTime::currentDateTime();
    _pendingAutoConnectBinaries.insert(pDriver);
}
void Controller::stopIndiDriver(const QString &pDriver)
{
    // Done before the FIFO write so YS also dismisses an exited driver
    // when indiserver itself is gone.
    forgetIndiDriverRequest(pDriver);
    scheduleIndiDriverStatus();

    int fd = ::open(INDI_FIFO_PATH, O_WRONLY | O_NONBLOCK);
    if (fd < 0)
    {
        mLogger->error("Cannot stop driver " + pDriver + ": FIFO not available (" + QString::fromLocal8Bit(strerror(errno)) + ")");
        return;
    }
    QByteArray cmd = ("stop " + pDriver + "\n").toLocal8Bit();
    ::write(fd, cmd.constData(), cmd.size());
    ::close(fd);

    _pendingMdpdBinaries.remove(pDriver);
    _pendingAutoConnectBinaries.remove(pDriver);
    _activeIndiDrivers.erase(
        std::remove_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                       [&](const IndiDriverInfo & d)
    {
        return d.binary == pDriver;
    }),
    _activeIndiDrivers.end());

    mLogger->info("Sent stop command for driver: " + pDriver);
    updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
}
void Controller::reloadIndiDriver(const QString &pDriver)
{
    stopIndiDriver(pDriver);
    // Keep it listed as starting during the restart delay.
    _requestedIndiDrivers.insert(pDriver, QDateTime::currentDateTimeUtc());
    scheduleIndiDriverStatus();
    QTimer::singleShot(500, this, [this, pDriver]()
    {
        startIndiDriver(pDriver);
    });
    mLogger->info("Reload requested for driver: " + pDriver);
}

void Controller::connectIndiDriver(const QString &pDriver)
{
    // A single binary can expose more than one live device at once
    // (confirmed live: two real PlayerOne cameras under the same
    // indi_playerone_ccd binary) - connect every one of them, not just
    // whichever happens to be first in _activeIndiDrivers.
    bool any = false;
    for (const IndiDriverInfo &d : _activeIndiDrivers)
    {
        if (d.binary != pDriver) continue;
        any = true;
        _indiBus->requestConnectDevice(d.liveName);
        mLogger->info("Sent connect command for device: " + d.liveName);
    }
    if (!any)
        mLogger->warning("Cannot connect " + pDriver + ": not an active driver");
}

void Controller::disconnectIndiDriver(const QString &pDriver)
{
    bool any = false;
    for (const IndiDriverInfo &d : _activeIndiDrivers)
    {
        if (d.binary != pDriver) continue;
        any = true;
        _indiBus->requestDisconnectDevice(d.liveName);
        mLogger->info("Sent disconnect command for device: " + d.liveName);
    }
    if (!any)
        mLogger->warning("Cannot disconnect " + pDriver + ": not an active driver");
}

// mdpd ("multiple devices per driver") drivers rename themselves at
// runtime to "<catalog label> <model>" once they know which actual
// hardware they're talking to - confirmed live: indi_qhy_ccd connected to
// a real camera reports itself on the bus as "QHY CCD QHYminiCam8M", not
// the XML catalog's generic "QHY CCD" label (indi_qhy.xml: <device
// label="QHY CCD" mdpd="true">). An exact match only ever catches
// non-mdpd drivers (simulators, most single-model devices). Picks the
// longest-matching catalog label among candidates, to stay unambiguous if
// two mdpd families' generic labels could otherwise both prefix-match the
// same live device name. Used by onIndiBusDeviceRegistered() to turn a
// bare live device name into a catalog entry, whether that device was
// already there when _indiBus connected (an orphaned indiserver) or just
// registered after a fresh startIndiDriver().
const IndiDriverInfo *Controller::bestCatalogMatchForLiveName(const QString &deviceLabel)
{
    const IndiDriverInfo *best = nullptr;
    for (const IndiDriverInfo &d : _indiDrivers)
    {
        bool match = (d.label == deviceLabel) ||
                     (d.mdpd && deviceLabel.startsWith(d.label + " "));
        if (match && (!best || d.label.length() > best->label.length()))
            best = &d;
    }
    return best;
}

// Raw OS-level inventory of every indiserver/indi_* process actually
// running on the machine, orphaned or not - deliberately independent of
// _indiserver mode and of the bus-level indiactivedrivers (_indiBus-driven,
// one entry per distinct device NAME on the bus, which can't tell two
// duplicate processes of the same driver apart if they expose the same
// device name). Read straight from /proc rather than shelling out to
// pgrep/ps, since this runs on every onSystemWatch() tick (issue #272:
// "j'ai vu des cas ou j'avais une dizaine de fois le driver indi_asi_ccd,
// aucune idee de comment").
QVariantList Controller::scanIndiOsProcesses() const
{
    QVariantList processes;
    QDir procDir("/proc");
    for (const QString &entry : procDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        bool isPid = false;
        qint64 pid = entry.toLongLong(&isPid);
        if (!isPid) continue;

        QFile cmdlineFile("/proc/" + entry + "/cmdline");
        if (!cmdlineFile.open(QIODevice::ReadOnly)) continue;
        QString argv0 = QString::fromLocal8Bit(cmdlineFile.readAll().split('\0').value(0));
        cmdlineFile.close();
        QString binary = QFileInfo(argv0).fileName();
        if (binary != "indiserver" && !binary.startsWith("indi_")) continue;

        qint64 ppid = 0;
        QFile statFile("/proc/" + entry + "/stat");
        if (statFile.open(QIODevice::ReadOnly))
        {
            // Fields after comm's closing ")" are space-separated starting
            // with state, then ppid - comm itself (field 2) can contain
            // spaces/parens, so this can't just be a plain split(' ').
            QString stat = QString(statFile.readAll());
            int closeParen = stat.lastIndexOf(')');
            if (closeParen >= 0)
                ppid = stat.mid(closeParen + 2).split(' ').value(1).toLongLong();
            statFile.close();
        }

        QVariantMap proc;
        proc["pid"]    = pid;
        proc["ppid"]   = ppid;
        proc["binary"] = binary;
        processes.append(proc);
    }
    return processes;
}

// Diagnostic cleanup action (issue #272's own taskmanager) - re-verifies
// the target PID is still a real indiserver/indi_* process right before
// killing it (never trusts the client's own label blindly), then SIGKILLs
// it directly: this is a deliberate, manual cleanup click, not something
// expected to be graceful.
void Controller::killIndiProcess(qint64 pPid)
{
    QFile cmdlineFile(QString("/proc/%1/cmdline").arg(pPid));
    if (!cmdlineFile.open(QIODevice::ReadOnly))
    {
        mLogger->warning("Cannot kill INDI process " + QString::number(pPid) + ": not found");
        return;
    }
    QString argv0 = QString::fromLocal8Bit(cmdlineFile.readAll().split('\0').value(0));
    cmdlineFile.close();
    QString binary = QFileInfo(argv0).fileName();
    if (binary != "indiserver" && !binary.startsWith("indi_"))
    {
        mLogger->warning("Refusing to kill PID " + QString::number(pPid) + ": not an INDI process (" + binary + ")");
        return;
    }

    if (::kill(static_cast<pid_t>(pPid), SIGKILL) != 0)
    {
        mLogger->warning("Failed to kill INDI process " + binary + " (PID " + QString::number(pPid) + "): " +
                         QString::fromLocal8Bit(strerror(errno)));
        return;
    }
    mLogger->info("Killed INDI process " + binary + " (PID " + QString::number(pPid) + ")");

    // The killed PID is the server we're tracking (managed or reused orphan
    // alike) - mirror stopIndi()'s own state reset rather than waiting on
    // _indiProcess's finished signal, which never fires at all for a reused
    // orphan (no QProcess tracking it).
    if (pPid == _indiPid)
    {
        if (_indiBus->isServerConnected()) _indiBus->disconnectServer();
        setIndiServerState(false);
        _indiPid = 0;
    }
    // No explicit resync needed either way: a killed driver process
    // makes indiserver notify every connected client (including _indiBus)
    // that its device is gone, same as a clean FIFO stop - and a killed
    // indiserver itself just dropped _indiBus's own connection above.
    // onIndiBusDeviceGone()/onIndiBusDisconnected() update
    // _activeIndiDrivers from there.
}

void Controller::onIndiBusRetryTimer()
{
    if (!_indiBus->isServerConnected())
        _indiBus->connectServer();

    // A pending mdpd binary that crashes/hangs before registering any
    // device would otherwise block every future mdpd start forever,
    // since startIndiDriver() refuses a second one while this set is
    // non-empty - give up on it after a generous timeout instead.
    if (!_pendingMdpdBinaries.isEmpty() && _pendingMdpdSince.isValid()
            && _pendingMdpdSince.secsTo(QDateTime::currentDateTime()) > 30)
    {
        mLogger->warning("Giving up waiting to resolve mdpd binary "
                          + *_pendingMdpdBinaries.begin() + " after 30s - it may have crashed or hung");
        _pendingMdpdBinaries.clear();
    }
    processIndiStartQueue();

    // Faster than the system watch tick, only while a requested driver has
    // no device on the bus and is still starting or just lost its device.
    // A running driver needs no scan: its crash first shows as a
    // device-gone event, which recomputes the states, and leaves it with
    // no device, so this tick then follows it. Drivers already "exited" or
    // "nodevice" are left to the system watch tick.
    for (auto it = _requestedIndiDrivers.constBegin(); it != _requestedIndiDrivers.constEnd(); ++it)
    {
        if (_settledIndiDrivers.contains(it.key()) || indiBinaryHasBusDevice(it.key())) continue;
        scheduleIndiDriverStatus();
        break;
    }
}

void Controller::onIndiBusConnected()
{
    mLogger->info("Connected to the INDI bus");
    // Nothing else to do here - INDI replays a defDevice/defProperty set
    // for every device already registered to any newly-connecting client,
    // so onIndiBusDeviceRegistered() below already fires for whatever was
    // there before this connection (an orphaned indiserver, issue #272),
    // exactly as it would for a device that registers after.

    // A bus disconnect clears _pendingAutoConnectBinaries, also the one
    // that follows startIndi() in startEquipment(). Connect the devices of
    // the started rig again when they (re)register.
    for (const QString &binary : _activeEquipment.drivers)
        if (!indiBinaryHasBusDevice(binary)) _pendingAutoConnectBinaries.insert(binary);
}

// A dropped bus connection (indiserver killed/crashed, or genuinely not
// reachable yet) leaves nothing on it trustworthy - mirrors
// IndiModule::serverDisconnected()'s own reasoning for its per-module
// LOVs, applied here to Controller's own bus-level driver list.
void Controller::onIndiBusDisconnected()
{
    _pendingMdpdBinaries.clear();
    _pendingAutoConnectBinaries.clear();
    _indiDeviceHealth.clear();
    _busIndiDevices.clear();
    if (!_activeIndiDrivers.isEmpty())
    {
        _activeIndiDrivers.clear();
        updateControllerData("indiactivedrivers", QVariantList());
    }
    scheduleIndiDriverStatus();
}

// Fires for every device the bus ever announces to _indiBus - a freshly
// started driver, or one already running on an indiserver _indiBus just
// connected to (orphan reattach, issue #272). No fixed delay, no guessed
// timeout: whatever this binary's actual registration latency turns out
// to be on the day (confirmed with a real ZWO ASI224MC deliberately kept
// on slow USB2), this fires the instant it actually happens.
void Controller::onIndiBusDeviceRegistered(QString deviceName)
{
    _busIndiDevices.insert(deviceName);
    const IndiDriverInfo *best = bestCatalogMatchForLiveName(deviceName);
    IndiDriverInfo fallback;
    if (!best)
    {
        // The catalog label can be a generic name the real device never
        // echoes at all (confirmed live: XML says "PlayerOne EFW", the
        // actual wheel announces itself as "PlayerOne POA Phoenix Wheel" -
        // no textual relation to match against). If exactly one mdpd
        // binary is currently pending, this device can only be the one
        // OST itself just started - attribute it directly instead of
        // guessing from the name. startIndiDriver() refuses to let a
        // second mdpd binary start while one is still pending, so size()
        // can never legitimately exceed 1 here any more - size()==1 is
        // enough to tell "ours" apart from "nothing of ours is pending".
        if (_pendingMdpdBinaries.size() == 1)
        {
            const QString binary = *_pendingMdpdBinaries.begin();
            for (const IndiDriverInfo &d : _indiDrivers)
                if (d.binary == binary) { fallback = d; break; }
            fallback.label = deviceName;
        }
        else
        {
            // Nothing of ours is pending (already running before this
            // connection, e.g. orphan reattach) - genuinely ambiguous.
            // Surface it anyway rather than dropping it silently (issue
            // #274): a device with no known binary/family still beats
            // one that's invisible everywhere with only a log line to
            // show for it.
            fallback.label = deviceName;
            mLogger->warning("Live device not in XML registry, shown without a known driver: " + deviceName);
        }
        best = &fallback;
    }

    bool alreadyThere = std::find_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                                     [&](const IndiDriverInfo & d)
    {
        return d.liveName == deviceName;
    }) != _activeIndiDrivers.end();
    if (!alreadyThere)
    {
        // Confirmed live with a real ZWO ASI224MC: indi_asi_ccd's own
        // hotplug detection first registers a generic placeholder device
        // under the bare catalog label itself (e.g. "ZWO CCD"), then -
        // once it actually identifies the attached camera, ~1s later on
        // this hardware - registers a second, properly-named device
        // ("ZWO CCD ASI224MC") without ever telling already-connected
        // clients the placeholder is gone. Only ever drop a lingering
        // entry whose live name is EXACTLY the bare catalog label - a
        // real physical unit always registers under "<label> <model>"
        // (confirmed live too: a real mdpd driver with two actual
        // cameras attached - PlayerOne Ceres and Poseidon - genuinely
        // needs both entries to coexist; erasing by binary alone, as a
        // first version of this did, silently dropped one of them).
        _activeIndiDrivers.erase(
            std::remove_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                           [&](const IndiDriverInfo & d)
        {
            return d.binary == best->binary && d.liveName == best->label;
        }),
        _activeIndiDrivers.end());
        IndiDriverInfo entry = *best;
        entry.liveName = deviceName;
        _activeIndiDrivers.append(entry);
        updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
    }
    else
    {
        // Entry published at start time: only its onBus flag changes.
        publishActiveIndiDriversIfChanged();
    }

    if (_pendingMdpdBinaries.remove(best->binary))
        mLogger->info("Resolved started driver " + best->binary + " as live device " + deviceName);
    // The next queued driver may have been waiting for this one.
    processIndiStartQueue();

    // Unknown binary (empty): onIndiBusDriverInfo() does this once
    // DRIVER_EXEC tells which binary owns the device.
    if (!best->binary.isEmpty())
        applyPendingIndiStartActions(deviceName, best->binary);
    // A device published at start time is only "running" once it is
    // really on the bus, which may not change indiactivedrivers.
    scheduleIndiDriverStatus();
}

void Controller::applyPendingIndiStartActions(const QString &deviceName, const QString &pBinary)
{
    // Tier 2 only: the port must be set before CONNECT goes out below, or
    // the driver tries whatever default/autodetect it has instead of the
    // one the user actually confirmed. take() both reads and clears it -
    // one-shot per registration, same binary pending twice would mean two
    // distinct physical units and only the first registrant should get it.
    const QString pendingPort = _pendingSerialPortByBinary.take(pBinary);
    if (!pendingPort.isEmpty())
    {
        _indiBus->requestSetPort(deviceName, pendingPort);
        mLogger->info("Set " + deviceName + " port to " + pendingPort);
    }

    if (_pendingAutoConnectBinaries.contains(pBinary))
    {
        // Scheduled per device name, not per binary - a driver that ends
        // up exposing several real devices at once (confirmed live: two
        // physical PlayerOne cameras under the same binary) needs each
        // one connected independently, not just whichever registered
        // last. The settle delay (not a guess at the device's own
        // registration time, which stays fully event-driven above) lets
        // a near-immediate rename like indi_asi_ccd's own placeholder
        // finish first; the liveName re-check after it discards this
        // attempt if that's exactly what happened to this device name
        // meanwhile; it never affects any other device name's own
        // pending attempt.
        QTimer::singleShot(300, this, [this, deviceName]()
        {
            auto it = std::find_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                                   [&](const IndiDriverInfo & d)
            {
                return d.liveName == deviceName;
            });
            if (it == _activeIndiDrivers.end()) return;
            _indiBus->requestConnectDevice(deviceName);
            mLogger->info("Sent connect command for device: " + deviceName);
        });
    }
}

void Controller::onIndiBusDeviceGone(QString deviceName)
{
    _busIndiDevices.remove(deviceName);
    bool removed = false;
    _activeIndiDrivers.erase(
        std::remove_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                       [&](const IndiDriverInfo & d)
    {
        if (d.liveName != deviceName) return false;
        removed = true;
        return true;
    }),
    _activeIndiDrivers.end());
    _indiDeviceHealth.remove(deviceName);
    if (removed)
        updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
    else
        scheduleIndiDriverStatus();
}

// Belt-and-suspenders against a driver that doesn't reliably reload its
// own saved config on connect by itself (Gilles, 2026-11-11: suspected
// for a while on certain drivers, confirmed looking flaky on a filter
// wheel) - CONFIG_PROCESS.CONFIG_LOAD is harmless to send again even if
// the driver already did its own, and applies regardless of who asked
// this device to connect (our own auto-connect, a manual YC, or a
// different client entirely).
void Controller::onIndiBusDeviceConnected(QString deviceName)
{
    _indiBus->requestLoadConfig(deviceName);
    mLogger->info("Sent config load command for device: " + deviceName);
}

QVariantList Controller::activeIndiDriversToVariant() const
{
    static const IndiDeviceHealth noHealth;
    QVariantList list;
    for (const auto &drv : _activeIndiDrivers)
    {
        const QString name = liveDeviceName(drv);
        auto it = _indiDeviceHealth.constFind(name);
        const IndiDeviceHealth &h = (it != _indiDeviceHealth.constEnd()) ? it.value() : noHealth;
        QVariantMap m;
        m["label"]         = drv.label;
        m["binary"]        = drv.binary;
        m["family"]        = drv.family;
        m["name"]          = name;
        // false for an entry published at start time, before the device
        // registered: its name is the catalog label, often not the real one.
        m["onBus"]         = _busIndiDevices.contains(name);
        m["connection"]    = h.connection;
        m["interfaces"]    = h.interfaces;
        m["driverExec"]    = h.driverExec;
        m["driverVersion"] = h.driverVersion;
        m["message"]       = h.message;
        m["messageTime"]   = h.messageTime;
        list.append(m);
    }
    return list;
}

void Controller::publishActiveIndiDriversIfChanged()
{
    const QVariantList list = activeIndiDriversToVariant();
    if (mControllerData.value("indiactivedrivers").toList() == list) return;
    sendControllerData("indiactivedrivers", list);
}

void Controller::scheduleIndiHealthPublish()
{
    // Not restarted on each call: a driver that never stops talking still
    // gets one publish every 300 ms.
    if (!_indiHealthPublishTimer->isActive())
        _indiHealthPublishTimer->start();
}

bool Controller::indiBinaryHasBusDevice(const QString &pBinary) const
{
    for (const IndiDriverInfo &d : _activeIndiDrivers)
    {
        if (d.binary != pBinary) continue;
        const QString name = liveDeviceName(d);
        if (_busIndiDevices.contains(name)) return true;
    }
    return false;
}

void Controller::scheduleIndiDriverStatus()
{
    // Before the timer exists (constructor), recompute right away.
    if (!_indiStatusTimer) { updateIndiDriverStatus(); return; }
    if (!_indiStatusTimer->isActive()) _indiStatusTimer->start();
}

void Controller::updateIndiDriverStatus()
{
    updateIndiDriverStatus(scanIndiOsProcesses());
}

// One entry per driver binary. A binary is listed when a local process
// runs it, OST requested it, or a device in _activeIndiDrivers belongs to
// it. The first matching rule gives the state:
//   duplicate  more than one local process
//   running    at least one of its devices is on the bus
//   starting   requested less than 30 s ago, not yet seen running
//   nodevice   a process runs but registered no device
//   exited     requested, no process, no device
//   nodevice   any other case: a published device, not on the bus, not requested
// Sorted by family, then label. No side effect.
QVariantList Controller::computeIndiDriverStates(const QVariantList &osProcesses) const
{
    static const int startWindowSecs = 30;
    const QDateTime now = QDateTime::currentDateTimeUtc();

    QMap<QString, QVariantList> pidsByBinary;
    for (const QVariant &p : osProcesses)
    {
        const QVariantMap proc = p.toMap();
        const QString binary = proc["binary"].toString();
        if (binary == "indiserver") continue;
        pidsByBinary[binary].append(proc["pid"]);
    }

    QSet<QString> binaries;
    for (auto it = pidsByBinary.constBegin(); it != pidsByBinary.constEnd(); ++it)
        binaries.insert(it.key());
    for (auto it = _requestedIndiDrivers.constBegin(); it != _requestedIndiDrivers.constEnd(); ++it)
        binaries.insert(it.key());
    for (const IndiDriverInfo &d : _activeIndiDrivers)
        if (!d.binary.isEmpty()) binaries.insert(d.binary);

    QVariantList list;
    for (const QString &binary : binaries)
    {
        QString label, family;
        const QList<IndiDriverInfo> entries = catalogEntriesForBinary(binary);
        if (!entries.isEmpty()) { label = entries.first().label; family = entries.first().family; }

        QStringList devices;
        int onBus = 0;
        for (const IndiDriverInfo &d : _activeIndiDrivers)
        {
            if (d.binary != binary) continue;
            const QString name = liveDeviceName(d);
            devices << name;
            if (_busIndiDevices.contains(name)) onBus++;
            if (family.isEmpty()) family = d.family;
        }
        if (label.isEmpty())
            label = devices.isEmpty() ? binary : devices.first();

        const QVariantList pids = pidsByBinary.value(binary);
        const bool requested = _requestedIndiDrivers.contains(binary);
        const QDateTime startedAt = _requestedIndiDrivers.value(binary);

        QString state;
        if (pids.size() > 1)
            state = "duplicate";
        else if (onBus > 0)
            state = "running";
        else if (requested && !_runningSeenIndiDrivers.contains(binary)
                 && startedAt.secsTo(now) < startWindowSecs)
            state = "starting";
        else if (!pids.isEmpty())
            state = "nodevice";
        else if (requested)
            state = "exited";
        else
            state = "nodevice";

        QVariantMap m;
        m["binary"]    = binary;
        m["label"]     = label;
        m["family"]    = family;
        m["state"]     = state;
        m["pids"]      = pids;
        m["devices"]   = devices;
        m["requested"] = requested;
        m["startedAt"] = requested ? startedAt.toString(Qt::ISODate) : QString();
        list.append(m);
    }

    std::sort(list.begin(), list.end(), [](const QVariant & a, const QVariant & b)
    {
        const QVariantMap ma = a.toMap(), mb = b.toMap();
        const QString fa = ma["family"].toString(), fb = mb["family"].toString();
        if (fa != fb) return fa < fb;
        return ma["label"].toString() < mb["label"].toString();
    });
    return list;
}

// Updates the state-tracking sets from a computed list and logs a warning
// once per exited driver. Returns the exited binaries that still have a
// start-time placeholder in _activeIndiDrivers.
QSet<QString> Controller::applyIndiDriverStateChanges(const QVariantList &list)
{
    QSet<QString> staleExited;
    QSet<QString> settled;
    for (const QVariant &v : list)
    {
        const QVariantMap m = v.toMap();
        const QString binary = m["binary"].toString();
        const QString state = m["state"].toString();

        if (state == "running" && m["requested"].toBool())
            _runningSeenIndiDrivers.insert(binary);
        if (state == "exited" || state == "nodevice")
            settled.insert(binary);
        // Exited before it registered: its start-time placeholder is still
        // published. Removed by the caller so the driver is not shown as
        // loaded and YL can start it again.
        if (state == "exited" && !m["devices"].toStringList().isEmpty())
            staleExited.insert(binary);

        if (state == "exited" && !_exitedWarnedIndiDrivers.contains(binary))
        {
            _exitedWarnedIndiDrivers.insert(binary);
            mLogger->warning("INDI driver " + binary + " exited without a stop request");
        }
        else if (state != "exited")
            _exitedWarnedIndiDrivers.remove(binary);
    }
    _settledIndiDrivers = settled;
    return staleExited;
}

void Controller::updateIndiDriverStatus(const QVariantList &osProcesses)
{
    QVariantList list = computeIndiDriverStates(osProcesses);
    const QSet<QString> staleExited = applyIndiDriverStateChanges(list);
    if (!staleExited.isEmpty())
    {
        _activeIndiDrivers.erase(
            std::remove_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                           [&](const IndiDriverInfo & d)
        {
            return staleExited.contains(d.binary);
        }),
        _activeIndiDrivers.end());
        for (const QString &binary : staleExited)
            _pendingMdpdBinaries.remove(binary);
        // sendControllerData(), not updateControllerData(): the states are
        // rebuilt right below, no need to schedule another recompute.
        sendControllerData("indiactivedrivers", activeIndiDriversToVariant());
        // Without the placeholders, the exited entries have no devices left.
        list = computeIndiDriverStates(osProcesses);
        applyIndiDriverStateChanges(list);
        // A queued mdpd driver may have been waiting for one of these.
        processIndiStartQueue();
    }

    if (mControllerData.contains("indidriverstatus")
            && mControllerData.value("indidriverstatus").toList() == list)
        return;
    updateControllerData("indidriverstatus", list);
}

void Controller::onIndiBusConnectionChanged(QString deviceName, QString connection)
{
    IndiDeviceHealth &h = _indiDeviceHealth[deviceName];
    if (h.connection == connection) return;
    h.connection = connection;
    scheduleIndiHealthPublish();
}

void Controller::onIndiBusDriverInfo(QString deviceName, QString driverExec, QString driverVersion,
                                     uint interfaces)
{
    // Bit order of INDI::BaseDevice::DRIVER_INTERFACE (libindi basedevice.h).
    static const char *const names[] =
    {
        "telescope", "ccd", "guider", "focuser", "filter", "dome", "gps", "weather",
        "ao", "dustcap", "lightbox", "detector", "rotator", "spectrograph", "correlator",
        "aux", "output", "input", "power", "imu", "pac"
    };
    QStringList decoded;
    for (uint bit = 0; bit < sizeof(names) / sizeof(names[0]); ++bit)
        if (interfaces & (1u << bit))
            decoded << QString(names[bit]);

    rememberDeviceDriver(deviceName, driverExec);
    IndiDeviceHealth &h = _indiDeviceHealth[deviceName];
    h.driverExec    = driverExec;
    h.driverVersion = driverVersion;
    h.interfaces    = decoded;

    // A device not found in the catalog by name (see
    // onIndiBusDeviceRegistered()) has no binary yet. DRIVER_EXEC tells
    // which binary owns it, so stop/reload/connect by binary work for it.
    bool attributed = false;
    if (!driverExec.isEmpty())
    {
        for (IndiDriverInfo &d : _activeIndiDrivers)
        {
            if (d.liveName != deviceName || !d.binary.isEmpty()) continue;
            d.binary = driverExec;
            const QList<IndiDriverInfo> entries = catalogEntriesForBinary(driverExec);
            if (!entries.isEmpty()) d.family = entries.first().family;
            attributed = true;
        }
    }
    if (!attributed)
    {
        scheduleIndiHealthPublish();
        return;
    }

    // Same as onIndiBusDeviceRegistered() once the binary is known: drop
    // the start-time placeholder (live name == a catalog label of this
    // binary, never seen on the bus), then apply the pending port and
    // auto-connect.
    QSet<QString> labels;
    for (const IndiDriverInfo &c : catalogEntriesForBinary(driverExec))
        labels.insert(c.label);
    _activeIndiDrivers.erase(
        std::remove_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                       [&](const IndiDriverInfo & d)
    {
        return d.binary == driverExec && d.liveName != deviceName
               && labels.contains(d.liveName) && !_busIndiDevices.contains(d.liveName);
    }),
    _activeIndiDrivers.end());
    // Binary changed: publish now and recompute driver states.
    updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
    applyPendingIndiStartActions(deviceName, driverExec);
}

void Controller::onIndiBusMessage(QString deviceName, QString message, QString time)
{
    IndiDeviceHealth &h = _indiDeviceHealth[deviceName];
    h.message     = message;
    h.messageTime = time;
    scheduleIndiHealthPublish();
}

void Controller::selectFolder(const QString &folder)
{
    // A folder selection is not a filesystem mutation: nothing was added or
    // removed on disk, only what the client is watching changed. Rebuild the
    // file list of the newly selected folder from scratch and replace it as a
    // whole (one "files" uc), instead of routing it through OnFileWatcherEvent's
    // diff logic, which would treat every file of the new folder as "added" and
    // every file of the old one as "removed" (a flood of af/df events entirely
    // redundant with the uc replacement that follows them). The folder tree
    // itself (ad/dd, "folders") is unaffected by a selection change and is not
    // rescanned/resent here.
    mSelectedFolder = folder;
    QStringList files;
    QDirIterator itFiles(mSelectedFolder, QDir::Files);
    while (itFiles.hasNext())
    {
        QString d = itFiles.next();
        d.replace(_webroot, "");
        files.append(d);
    }
    mFilesList = files;
    mControllerData["files"] = mFilesList;
    wshandler->onControllerEvent(OST::EvType::uc, "files", QVariant(mFilesList), nullptr);
}
void Controller::toggleSelectedItem(const QString &item, bool selected)
{
    if (selected)
    {
        if (!mSelectedItems.contains(item)) mSelectedItems.append(item);
    }
    else
    {
        mSelectedItems.removeAll(item);
    }
    updateControllerData("selecteditems", QVariant(mSelectedItems));
}
void Controller::clearSelection()
{
    mSelectedItems.clear();
    updateControllerData("selecteditems", QVariant(mSelectedItems));
}
void Controller::startZipExport()
{
    if (mSelectedItems.isEmpty())
    {
        logError("Controller::startZipExport - selection is empty");
        return;
    }

    // Snapshot now: mSelectedItems is deliberately left untouched after
    // this, so the client can immediately adjust it and fire another FZ
    // for a second, independent job without waiting on this one.
    QStringList snapshot = mSelectedItems;

    QDir exportsDir(_webroot + ZIP_EXPORTS_SUBFOLDER);
    if (!exportsDir.exists() && !exportsDir.mkpath("."))
    {
        logError("Controller::startZipExport - could not create %1", {exportsDir.path()});
        return;
    }

    ZipExportJob job;
    job.id = QString::number(++mNextZipJobId);
    job.outputPath = exportsDir.filePath("export-" + job.id + ".zip");
    job.state = "running";
    job.createdAt = QDateTime::currentMSecsSinceEpoch();

    // Dropping the leading "/" each item already carries (same convention
    // as mFilesList/mFoldersList) and running zip from the webroot itself
    // keeps the archive's own internal paths webroot-relative, instead of
    // embedding the server's absolute filesystem layout. The webroot root
    // itself is the empty string in that convention ("folders" in
    // controller.en.md), which zip can't take as-is - "." (the current,
    // already-webroot directory) is the equivalent argument for it.
    QStringList relativeItems;
    for (const QString &item : snapshot)
    {
        if (item.isEmpty()) relativeItems.append(".");
        else relativeItems.append(item.startsWith("/") ? item.mid(1) : item);
    }

    QProcess *process = new QProcess(this);
    process->setWorkingDirectory(_webroot);
    job.process = process;
    mZipJobs[job.id] = job;

    QString jobId = job.id;
    connect(process, &QProcess::finished, this, [this, jobId](int exitCode, QProcess::ExitStatus exitStatus)
    {
        onZipExportFinished(jobId, exitCode, exitStatus);
    });

    QStringList args;
    args << "-r" << job.outputPath << relativeItems;
    process->start("zip", args);

    publishZipJobs();
}
void Controller::onZipExportFinished(const QString &jobId, int exitCode, QProcess::ExitStatus exitStatus)
{
    if (!mZipJobs.contains(jobId)) return;
    ZipExportJob &job = mZipJobs[jobId];

    // zip's own exit code 0 is a clean success; some non-zero codes (e.g.
    // 12, nothing to do) still leave a usable archive but are treated as
    // an error here too - good enough for a first version, nothing in the
    // selection should ever legitimately be unreadable.
    if (exitStatus == QProcess::NormalExit && exitCode == 0)
    {
        job.state = "done";
        job.link = ZIP_EXPORTS_SUBFOLDER + "/" + QFileInfo(job.outputPath).fileName();
        logInfo("Controller::onZipExportFinished - job %1 done: %2", {jobId, job.link});
    }
    else
    {
        job.state = "error";
        logError("Controller::onZipExportFinished - job %1 failed (exit code %2)", {jobId, QString::number(exitCode)});
    }
    job.process->deleteLater();
    job.process = nullptr;
    publishZipJobs();
}
void Controller::publishZipJobs()
{
    QVariantList list;
    for (const ZipExportJob &job : mZipJobs)
    {
        QVariantMap m;
        m["id"] = job.id;
        m["state"] = job.state;
        m["link"] = job.link;
        m["createdat"] = job.createdAt;
        list.append(m);
    }
    updateControllerData("zipjobs", QVariant(list));
}
void Controller::purgeLogs(const QStringList &sources)
{
    if (sources.isEmpty())
    {
        logError("Controller::purgeLogs - empty source list");
        return;
    }
    mLogger->purgeBySource(sources);
    wshandler->broadcastLogsReplaced();
}
void Controller::OnFileWatcherEvent(const QString &pEvent)
{
    // Folder tree: always a full recursive rescan of the whole webroot,
    // regardless of which watched path (webroot itself or the currently
    // selected folder) raised the signal. Folder visibility is global by
    // design: a client browsing one branch still has to learn about folders
    // appearing or disappearing in another one, so this cannot be scoped to
    // pEvent the way the files scan below is.
    QStringList folders;
    QDirIterator itFolders(_webroot, QDirIterator::Subdirectories);
    while (itFolders.hasNext())
    {
        QString d = itFolders.next();
        d.replace(_webroot, "");
        if (d.endsWith("/.") || d.endsWith("/.."))
        {
            QString dd = d;
            dd.replace("/..", "");
            dd.replace("/.", "");
            if (!folders.contains(dd))
            {
                folders.append(dd);
            }
        }
    }

    // A single real filesystem change can raise more than one directoryChanged
    // signal (the OS/Qt watcher is not deduplicated upstream). Track whether
    // this pass actually found a difference and skip a broadcast when it
    // didn't, instead of resending the same list on every spurious extra
    // signal - folders and files are tracked separately so a files-only
    // change doesn't also resend the (unchanged) folder list, and vice versa.
    bool foldersChanged = false;
    for (const auto &i : folders)
    {
        if (!mFoldersList.contains(i) )
        {
            wshandler->processFileEvent("ad", i);
            mFoldersList.append(i);
            foldersChanged = true;
        }
    }
    for (const auto &i : QStringList(mFoldersList))    // iterate a copy: mFoldersList is mutated below
    {
        if (!folders.contains(i) )
        {
            wshandler->processFileEvent("dd", i);
            mFoldersList.removeOne(i);
            foldersChanged = true;
        }
    }
    if (foldersChanged)
    {
        mControllerData["folders"] = mFoldersList;
        wshandler->onControllerEvent(OST::EvType::uc, "folders", QVariant(mFoldersList), nullptr);
    }

    // Files: only the selected folder's content is watched and broadcast. If
    // the change that raised this signal isn't the selected folder itself
    // (e.g. it's the permanent webroot watch catching a folder appearing
    // elsewhere), there is nothing to do here.
    if (pEvent != mSelectedFolder)
    {
        return;
    }

    QStringList files;
    QDirIterator itFiles(mSelectedFolder, QDir::Files);
    while (itFiles.hasNext())
    {
        QString d = itFiles.next();
        d.replace(_webroot, "");
        files.append(d);
    }

    bool filesChanged = false;
    for (const auto &i : files)
    {
        if (!mFilesList.contains(i) )
        {
            wshandler->processFileEvent("af", i);
            mFilesList.append(i);
            filesChanged = true;
        }
    }
    for (const auto &i : QStringList(mFilesList))    // iterate a copy: mFilesList is mutated below
    {
        if (!files.contains(i) )
        {
            wshandler->processFileEvent("df", i);
            mFilesList.removeOne(i);
            filesChanged = true;
        }
    }
    if (filesChanged)
    {
        mControllerData["files"] = mFilesList;
        wshandler->onControllerEvent(OST::EvType::uc, "files", QVariant(mFilesList), nullptr);
    }
}
void Controller::OnFileChangeEvent(const QString &pEvent)
{
    //qDebug() << "****************************************** FileChanged" << pEvent;
}

void Controller::logDebug(const QString &message)
{
    logDebug(message, {});
}
void Controller::logDebug(const QString &message, const QVariantList &args)
{
    // Log to console (server language)
    mLogger->onLog(OST::LogLevel::Debug, message, args, "CT");

    // Broadcast to WebSocket clients (each in their language)
    wshandler->onLog(OST::LogLevel::Debug, message, args, "CT");
}
void Controller::logInfo(const QString &message)
{
    logInfo(message, {});
}
void Controller::logInfo(const QString &message, const QVariantList &args)
{
    // Log to console (server language)
    mLogger->onLog(OST::LogLevel::Info, message, args, "CT");

    // Broadcast to WebSocket clients (each in their language)
    wshandler->onLog(OST::LogLevel::Info, message, args, "CT");
}
void Controller::logError(const QString &message)
{
    logError(message, {});
}
void Controller::logError(const QString &message, const QVariantList &args)
{
    // Log to console (server language)
    mLogger->onLog(OST::LogLevel::Error, message, args, "CT");

    // Broadcast to WebSocket clients (each in their language)
    wshandler->onLog(OST::LogLevel::Error, message, args, "CT");
}
void Controller::logCritical(const QString &message)
{
    logCritical(message, {});
}
void Controller::logCritical(const QString &message, const QVariantList &args)
{
    // Log to console (server language)
    mLogger->onLog(OST::LogLevel::Critical, message, args, "CT");

    // Broadcast to WebSocket clients (each in their language)
    wshandler->onLog(OST::LogLevel::Critical, message, args, "CT");
}
QJsonObject Controller::getModulesDump(QString clientgrant, QString clientLanguage)
{
    QJsonObject result, dump, files, modules;
    dump["grant-client"] = clientgrant;
    dump["grant-server"] = _grant;

    if (clientgrant == "-1")
    {
        result["d"] = dump;
        return result;
    }

    files["folders"] = QJsonArray::fromStringList(mFoldersList);
    files["files"] = QJsonArray::fromStringList(mFilesList);
    files["selectedfolder"] = mSelectedFolder;

    QList<Basemodule *> allmodules = findChildren<Basemodule *>(QString(), Qt::FindChildrenRecursively);
    for (Basemodule *module : allmodules)
    {
        modules[module->getModuleName()] = OST::ModuleJsonDumper(OST::EvType::aa, QVariant(), nullptr, nullptr, nullptr, module);
    }

    dump["m"] = modules;
    dump["files"] = files;
    dump["logs"] = mLogger->getJsonHistory(clientLanguage);
    dump["serverlng"] = _lng;
    dump["controllerdata"] = QJsonObject().fromVariantMap(mControllerData);

    QJsonObject lovs;
    foreach(const QString &key, mControllerLovs.keys())
    {
        OST::LovJsonDumper d;
        mControllerLovs[key]->accept(&d);
        lovs[key] = d.getResult();
    }
    dump["lovs"] = lovs;

    result["d"] = dump;
    return result;
}
void Controller::updateControllerData(QString key, QVariant data)
{
    sendControllerData(key, data);
    // Driver states depend on the device list: keep them in step.
    if (key == "indiactivedrivers")
        scheduleIndiDriverStatus();
}
void Controller::sendControllerData(const QString &key, const QVariant &data)
{
    mControllerData[key] = data;
    wshandler->onControllerEvent(OST::EvType::uc, key, data, nullptr);
}
void Controller::onInterModuleRequest(OST::ExtEvent event)
{
    Basemodule *pSenderModule = qobject_cast<Basemodule *>(sender());

    QList<Basemodule *> modules = findChildren<Basemodule *>(event.mod, Qt::FindChildrenRecursively);

    if (modules.size() == 0)
    {
        logError("Controller::onInterModuleRequest - module not found : %1", {event.mod});
        if (pSenderModule) pSenderModule->onInterModuleRequestFailed(event.mod, event);
        return;
    }
    if (modules.size() > 1)
    {
        logError("Controller::onInterModuleRequest - problem finding module : %1 %2 ", {event.mod, modules.size()});
        if (pSenderModule) pSenderModule->onInterModuleRequestFailed(event.mod, event);
        return;
    }

    //logDebug("Controller::onInterModuleRequest %1 %2 %3 %4", {OST::ExtEvToString(event.ev), event.mod, event.prpkey, event.data});

    Basemodule *pTargetModule = modules[0];
    pTargetModule->onExternalEventRoot(event);


}
void Controller::onSystemWatch()
{
    QVariantMap data;

    // --- RAM ---
    {
        QFile f("/proc/meminfo");
        if (f.open(QIODevice::ReadOnly))
        {
            quint64 memTotal = 0, memAvailable = 0;
            const QStringList lines = QString(f.readAll()).split('\n');
            f.close();
            for (const QString &raw : lines)
            {
                const QString     line  = raw.simplified();
                const QStringList parts = line.split(' ');
                if (line.startsWith("MemTotal:"))          memTotal     = parts.value(1).toULongLong();
                else if (line.startsWith("MemAvailable:")) memAvailable = parts.value(1).toULongLong();
            }
            QVariantMap ram;
            ram["used_mb"]  = (quint64)((memTotal - memAvailable) / 1024);
            ram["total_mb"] = (quint64)(memTotal / 1024);
            data["ram"] = ram;
        }
    }

    // --- CPU (load averages) ---
    {
        QFile f("/proc/loadavg");
        if (f.open(QIODevice::ReadOnly))
        {
            const QStringList p = QString(f.readAll()).simplified().split(' ');
            f.close();
            QVariantMap cpu;
            cpu["load_1m"]  = p.value(0).toDouble();
            cpu["load_5m"]  = p.value(1).toDouble();
            cpu["load_15m"] = p.value(2).toDouble();
            data["cpu"] = cpu;
        }
    }

    // --- Network (throughput + IP + wifi details) ---
    // Wifi details matter here because in the field this machine is often
    // the one joining a phone/hotspot wifi rather than a fixed LAN - seeing
    // which network it actually joined, and the signal strength, isn't
    // visible anywhere else.
    {
        QFile f("/proc/net/dev");
        if (f.open(QIODevice::ReadOnly))
        {
            const double elapsedSec = mNetTimer.restart() / 1000.0;
            const QStringList lines = QString(f.readAll()).split('\n');
            f.close();
            QVariantList interfaces;
            for (const QString &raw : lines)
            {
                const QString line = raw.simplified();
                if (!line.contains(':')) continue;
                const QString iface = line.section(':', 0, 0).simplified();
                if (iface == "lo") continue;
                const QStringList fields = line.section(':', 1).simplified().split(' ');
                if (fields.size() < 9) continue;
                const quint64 rx = fields.value(0).toULongLong();
                const quint64 tx = fields.value(8).toULongLong();
                QVariantMap net;
                net["iface"] = iface;
                if (mNetPrevRx.contains(iface) && elapsedSec > 0)
                {
                    net["rx_kbps"] = (rx - mNetPrevRx[iface]) / 1024.0 / elapsedSec;
                    net["tx_kbps"] = (tx - mNetPrevTx[iface]) / 1024.0 / elapsedSec;
                }
                else
                {
                    net["rx_kbps"] = 0.0;
                    net["tx_kbps"] = 0.0;
                }
                mNetPrevRx[iface] = rx;
                mNetPrevTx[iface] = tx;

                QStringList ips;
                const QNetworkInterface qni = QNetworkInterface::interfaceFromName(iface);
                if (qni.isValid())
                    for (const QNetworkAddressEntry &e : qni.addressEntries())
                        if (e.ip().protocol() == QAbstractSocket::IPv4Protocol)
                            ips.append(e.ip().toString());
                net["ip"] = ips.join(", ");

                const bool isWifi = QFile::exists("/sys/class/net/" + iface + "/wireless");
                net["isWifi"] = isWifi;
                if (isWifi)
                {
                    // Best-effort: works whether the connection is managed by
                    // NetworkManager, wpa_supplicant directly, or anything
                    // else - iw talks to the kernel's nl80211 state, not to
                    // whichever connection manager set it up. Silently empty
                    // if iw isn't installed or the interface isn't connected.
                    // 200ms, not the original 1000ms: iw talks to the
                    // local kernel (nl80211), a real connected interface
                    // answers in a few ms - this still blocks the main
                    // thread (onSystemWatch() runs on it), just for a much
                    // shorter worst case than before.
                    QProcess iw;
                    iw.start("iw", {"dev", iface, "link"});
                    if (iw.waitForFinished(200) && iw.exitCode() == 0)
                    {
                        const QString out = QString(iw.readAllStandardOutput());
                        QRegularExpressionMatch m;
                        m = QRegularExpression("SSID:\\s*(.+)").match(out);
                        if (m.hasMatch()) net["ssid"] = m.captured(1).trimmed();
                        m = QRegularExpression("signal:\\s*(-?\\d+)\\s*dBm").match(out);
                        if (m.hasMatch()) net["signalDbm"] = m.captured(1).toInt();
                        m = QRegularExpression("tx bitrate:\\s*([\\d.]+)\\s*MBit/s").match(out);
                        if (m.hasMatch()) net["bitrateMbps"] = m.captured(1).toDouble();
                    }
                }
                interfaces.append(net);
            }
            data["network"] = interfaces;
        }
    }

    // --- CPU Temperature (hwmon: coretemp=Intel, k10temp=AMD) ---
    {
        static const QStringList cpuSensors = {"coretemp", "k10temp"};
        QDir hwmonDir("/sys/class/hwmon");
        const QStringList hwmons = hwmonDir.entryList(QStringList() << "hwmon*", QDir::Dirs);
        QVariantList temperatures;
        for (const QString &hwmon : hwmons)
        {
            const QString base = "/sys/class/hwmon/" + hwmon;
            QFile nameFile(base + "/name");
            if (!nameFile.open(QIODevice::ReadOnly)) continue;
            const QString name = QString(nameFile.readAll()).simplified();
            nameFile.close();
            if (!cpuSensors.contains(name)) continue;

            // Read all temp*_input files in this hwmon
            QDir dir(base);
            const QStringList inputs = dir.entryList(QStringList() << "temp*_input", QDir::Files);
            for (const QString &inputFile : inputs)
            {
                QFile tempFile(base + "/" + inputFile);
                if (!tempFile.open(QIODevice::ReadOnly)) continue;
                const int milliC = QString(tempFile.readAll()).simplified().toInt();
                tempFile.close();

                // Try to read the matching label (temp1_input -> temp1_label)
                QString label = name;
                const QString labelName = QString(inputFile).replace("_input", "_label");
                QFile labelFile(base + "/" + labelName);
                if (labelFile.open(QIODevice::ReadOnly))
                {
                    label = QString(labelFile.readAll()).simplified();
                    labelFile.close();
                }

                QVariantMap t;
                t["type"]   = label;
                t["temp_c"] = milliC / 1000.0;
                temperatures.append(t);
            }
        }
        data["temperatures"] = temperatures;
    }

    // --- Disks ---
    {
        QFile f("/proc/mounts");
        if (f.open(QIODevice::ReadOnly))
        {
            const QStringList lines = QString(f.readAll()).split('\n');
            f.close();
            QStringList    seen;
            QVariantList   disks;
            for (const QString &raw : lines)
            {
                const QStringList parts = raw.split(' ');
                if (parts.size() < 3) continue;
                const QString device     = parts[0];
                const QString mountpoint = parts[1];
                if (!device.startsWith("/dev/") || device.startsWith("/dev/loop")) continue;
                if (seen.contains(device)) continue;
                seen.append(device);
                struct statvfs st;
                if (::statvfs(mountpoint.toLocal8Bit().constData(), &st) == 0)
                {
                    const quint64 total = (quint64)st.f_blocks * st.f_frsize;
                    const quint64 used  = total - (quint64)st.f_bavail * st.f_frsize;
                    QVariantMap disk;
                    disk["device"]     = device;
                    disk["mountpoint"] = mountpoint;
                    disk["used_gb"]    = QString::number(used  / 1073741824.0, 'f', 1).toDouble();
                    disk["total_gb"]   = QString::number(total / 1073741824.0, 'f', 1).toDouble();
                    disks.append(disk);
                }
            }
            data["disks"] = disks;
        }
    }

    // --- USB devices (negotiated speed, to catch a USB3 device stuck on a
    // USB2 port/cable/hub) ---
    data["usb"] = scanUsbDevices();

    // --- INDI server ---
    // issue #274 rethink: _indiBus is a persistent, event-driven
    // connection (mode-independent - "N" or "Y" alike, just a client of
    // whatever is listening on localhost:7624), so this flag is read
    // straight off it instead of pgrep-ing for the process on every tick.
    // _activeIndiDrivers/indiactivedrivers no longer need resyncing here
    // either - onIndiBusDeviceRegistered()/onIndiBusDeviceGone()/
    // onIndiBusDisconnected() already keep them live as the bus itself
    // changes, driver dying on its own or killed out of band included.
    data["indiserverrunning"] = _indiBus->isServerConnected();

    // --- INDI OS-level process inventory (diagnostic taskmanager) ---
    // Unconditional, unlike the indiserverrunning block above - useful in
    // every _indiserver mode, see scanIndiOsProcesses()'s own comment.
    data["indiosprocesses"] = scanIndiOsProcesses();

    updateControllerData("systemwatcher", data);
    updateIndiDriverStatus(data["indiosprocesses"].toList());
}

void Controller::forceAdminPassword(const QString &pw)
{
    /* We do this at controller level to forbid DBmanager inherited instances to do it ... */
    if (pw == "") return;
    if(!QSqlDatabase::isDriverAvailable("QSQLITE"))
    {
        logError("forceAdminPassword - ERROR: QSQLITE driver unavailable");
        return;
    }
    QString dbfile = _dbpath + "ost.db";
    bool mDbExists = QFile::exists(dbfile);
    if (!mDbExists)
    {
        logError("forceAdminPassword - db file not found %1", {dbfile});
        return;
    }
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "TEMP");
    db.setDatabaseName(dbfile);

    QSqlQuery query = QSqlQuery(db);
    if(!db.open())
    {
        logError("forceAdminPassword - ERROR: %1 - %2", {db.databaseName(), db.lastError().text()});
        return ;
    }
    QString sql = "UPDATE USERS SET PW=? WHERE LOGIN='ADMIN'";
    query.prepare(sql);
    query.addBindValue(DBManager::hashPassword(pw));
    if (!query.exec())
    {
        logError("forceAdminPassword - ERROR SQL = %1", {sql});
        logError("forceAdminPassword - ERROR : %1", {query.lastError().text()});
    }
    else
    {
        logInfo("forceAdminPassword - OK");
    }

    db.close();
}
