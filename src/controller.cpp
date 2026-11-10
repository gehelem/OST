#include "controller.h"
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

    ls = new OST::LovString("indiconfigurations");
    createControllerLov("indiconfigurations", ls);

    ls = new OST::LovString("optics");
    createControllerLov("optics", ls);
    ls = new OST::LovString("servers");
    createControllerLov("servers", ls);
    ls = new OST::LovString("equipments");
    createControllerLov("equipments", ls);
    ls = new OST::LovString("locations");
    createControllerLov("locations", ls);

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
            driverList.append(m);
        }
        updateControllerData("indidrivers", driverList);
    }

    if (_indiserver != "N")
    {
        this->startIndi();
    }
    // "N": OST doesn't manage an embedded indiserver, so there is no startup
    // or ongoing hook of its own to query the bus from here - onSystemWatch()
    // checks it on every tick instead, same as the rest of its metrics.

    // Empty here means genuinely nothing to load (no --configuration, and
    // no LAST_CONFIGURATION_FILE to fall back to either - see ost.cpp's
    // own main()) - skip rather than logging a confusing "Configuration
    // not found" for a load nobody actually asked for.
    if (!_conf.isEmpty()) loadConf(_conf);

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


bool Controller::loadModule(QString lib, QString label, QString profile)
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
    OST::LovString* il = static_cast<OST::LovString*>(getControllerLovs()["indiconfigurations"]);
    il->lovClear();

    // List every known configuration regardless of whether pConf itself
    // resolves below, so a missing startup configuration doesn't leave
    // availableconfs/indiconfigurations empty.
    QVariantMap confs;
    dbmanager->getDbConfigurations(confs);
    for(QVariantMap::const_iterator iter = confs.begin(); iter != confs.end(); ++iter)
    {
        l->lovAdd(iter.key(), iter.key());
    }
    updateControllerData("availableconfs", QVariant(confs));

    QVariantMap indiConfs;
    dbmanager->getIndiConfigurations(indiConfs);
    for(QVariantMap::const_iterator iter = indiConfs.begin(); iter != indiConfs.end(); ++iter)
    {
        il->lovAdd(iter.key(), iter.key());
    }
    updateControllerData("indiconfigurations", QVariant(indiConfs));

    if (!dbmanager->getDbConfiguration(pConf, result))
    {
        logError("Load configuration %1 failed", {pConf});
        return;
    }
    if (result.size() == 0)
    {
        logError("Configuration %1 not found", {pConf});
        return;
    }
    for(QVariantMap::const_iterator iter = result.begin(); iter != result.end(); ++iter)
    {
        QVariantMap line = iter.value().toMap();
        QString namewithoutblanks = iter.key();
        namewithoutblanks.replace(" ", "");
        loadModule(line["moduletype"].toString(), iter.key(), line["profilename"].toString());
    }
    logInfo("Load configuration %1 sucessfull", {pConf});

    loadIndiConfiguration(pConf);

    updateControllerData("currentconf", QVariant(pConf));
    rememberLastConfiguration(pConf);
}
// Starts every INDI driver saved under pConf (INDICONFIGURATIONS), resolving
// each saved driver label against the XML registry (_indiDrivers). Also
// usable standalone (YK), independent of loading a full module
// configuration.
void Controller::loadIndiConfiguration(const QString &pConf)
{
    QStringList driverLabels;
    if (!dbmanager->getIndiConfiguration(pConf, driverLabels)) return;
    for (const QString &label : driverLabels)
    {
        auto it = std::find_if(_indiDrivers.begin(), _indiDrivers.end(),
                               [&](const IndiDriverInfo & d)
        {
            return d.label == label;
        });
        if (it != _indiDrivers.end())
            startIndiDriver(it->binary);
        else
            logError("INDI driver not found in XML registry: %1", {label});
    }
}
void Controller::saveConf(const QString &pConf)
{
    OST::LovString* l = static_cast<OST::LovString*>(getControllerLovs()["availableconfs"]);
    l->lovClear();
    OST::LovString* il = static_cast<OST::LovString*>(getControllerLovs()["indiconfigurations"]);
    il->lovClear();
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
            ms[m->getModuleName()] = n;
        }
    }
    if (!dbmanager->saveDbConfiguration(pConf, ms))
    {
        logError("Save configuration %1 failed", {pConf});
        return;
    }
    logInfo("Save configuration %1 sucessfull", {pConf});

    QStringList driverLabels;
    for (const IndiDriverInfo &drv : _activeIndiDrivers)
        driverLabels.append(drv.label);
    if (!dbmanager->saveIndiConfiguration(pConf, driverLabels))
        logError("Save INDI configuration %1 failed", {pConf});

    updateControllerData("currentconf", QVariant(pConf));
    rememberLastConfiguration(pConf);
    QVariantMap confs;
    dbmanager->getDbConfigurations(confs);
    for(QVariantMap::const_iterator iter = confs.begin(); iter != confs.end(); ++iter)
    {
        l->lovAdd(iter.key(), iter.key());
    }
    updateControllerData("availableconfs", QVariant(confs));

    QVariantMap indiConfs;
    dbmanager->getIndiConfigurations(indiConfs);
    for(QVariantMap::const_iterator iter = indiConfs.begin(); iter != indiConfs.end(); ++iter)
    {
        il->lovAdd(iter.key(), iter.key());
    }
    updateControllerData("indiconfigurations", QVariant(indiConfs));
}
// Removes a saved configuration (module list + INDI drivers) from the DB
// and republishes availableconfs/indiconfigurations, same refresh as
// loadConf()/saveConf(). Does not touch whatever is currently loaded/
// running - only the saved record disappears. Clears currentconf if it
// was pointing at the configuration just deleted.
void Controller::deleteConfiguration(const QString &pConf)
{
    if (!dbmanager->deleteDbConfiguration(pConf))
    {
        logError("Delete configuration %1 failed", {pConf});
        return;
    }
    if (!dbmanager->deleteIndiConfiguration(pConf))
        logError("Delete INDI configuration %1 failed", {pConf});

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

    OST::LovString* il = static_cast<OST::LovString*>(getControllerLovs()["indiconfigurations"]);
    il->lovClear();
    QVariantMap indiConfs2;
    dbmanager->getIndiConfigurations(indiConfs2);
    for (QVariantMap::const_iterator iter = indiConfs2.begin(); iter != indiConfs2.end(); ++iter)
        il->lovAdd(iter.key(), iter.key());
    updateControllerData("indiconfigurations", QVariant(indiConfs2));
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
    if (evt == OST::EvType::gu || evt == OST::EvType::gu  )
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
            mod->getStore()[prp->key()]->accept(&d);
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
            saveConf(event.data["name"].toString());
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
        case OST::ExtEvType::ML:
        {
            loadModule(event.data["lib"].toString(), event.data["label"].toString(), event.data["profile"].toString());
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
        case OST::ExtEvType::YK:
        {
            loadIndiConfiguration(event.data["name"].toString());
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
        case OST::ExtEvType::MR:
        {
            checkModules(true);
            updateControllerData("libraries", _availableModuleLibs);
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
            if (!((tt == "libostmaincontrol" ) || (tt == "libostbasemodule" ) || (tt == "libostindimodule" )))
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
        if (!line.trimmed().isEmpty())
            mLogger->warning("[indiserver] " + line.trimmed());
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
    // Invalidate any indi_getprop query still in flight from a previous
    // server lifetime (same staleness race guarded against elsewhere -
    // see queryActiveIndiDrivers()'s own comment).
    ++_indiGeneration;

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
        int fd = ::open("/tmp/ostserverIndiFIFO", O_WRONLY | O_NONBLOCK);
        if (fd >= 0)
        {
            ::close(fd);
            _indiPid = pidStr.toInt();
            mLogger->info("Reusing orphaned indiserver (PID " + pidStr + ")");
            queryActiveIndiDrivers();
            setIndiServerState(true);
            return;
        }
        mLogger->warning("Orphaned indiserver found but FIFO unusable — restarting");
        ::kill(pidStr.toInt(), SIGKILL);
        QThread::msleep(300);
    }

    QProcess::execute("rm",    {"-f", "/tmp/ostserverIndiFIFO"});
    QProcess::execute("mkfifo", {"/tmp/ostserverIndiFIFO"});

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
    _indiProcess->start("indiserver", {"-f", "/tmp/ostserverIndiFIFO", "-m", "1000", "-r", "0"});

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
        int fd = ::open("/tmp/ostserverIndiFIFO", O_WRONLY | O_NONBLOCK);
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
}
void Controller::stopIndi(void)
{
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
    ++_indiGeneration;
    _activeIndiDrivers.clear();
    updateControllerData("indiactivedrivers", QVariantList());
}
void Controller::startIndiDriver(const QString &pDriver)
{
    if (std::find_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                     [&](const IndiDriverInfo & d)
{
    return d.binary == pDriver;
}) != _activeIndiDrivers.end())
    {
        mLogger->info("Driver already active, skipping: " + pDriver);
        return;
    }

    int fd = ::open("/tmp/ostserverIndiFIFO", O_WRONLY | O_NONBLOCK);
    if (fd < 0)
    {
        mLogger->error("Cannot start driver " + pDriver + ": FIFO not available (" + QString::fromLocal8Bit(strerror(errno)) + ")");
        return;
    }
    QByteArray cmd = ("start " + pDriver + "\n").toLocal8Bit();
    ::write(fd, cmd.constData(), cmd.size());
    ::close(fd);
    mLogger->info("Sent start command for driver: " + pDriver);

    // A driver that is started but never connected never announces its
    // actual properties/capabilities on the bus - every caller (the setup
    // wizard, buildIndiPanel's own "start" button, anything else) was
    // otherwise on its own to remember to connect it afterward, same
    // mistake waiting to happen everywhere (issue #273). Connecting here
    // instead, once, needs no catalog resolution at all - only the live
    // bus (resolveIndiDeviceNames(), same one connectIndiDriver() itself
    // already calls), available as soon as the driver process registers -
    // shorter than the mdpd resolution's own 500ms below, tuned against
    // real hardware; raise it back up if a slower driver ever needs it.
    QTimer::singleShot(100, this, [this, pDriver]()
    {
        connectIndiDriver(pDriver);
    });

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
        // The common, unambiguous case: this binary maps to exactly one
        // catalog entry, resolved and published right away. Not mdpd, so
        // the live device name is necessarily the same string as the
        // catalog label (that's what made this an exact, unambiguous
        // match in the first place).
        IndiDriverInfo entry = candidates.first();
        entry.liveName = entry.label;
        _activeIndiDrivers.append(entry);
        updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
        return;
    }

    // Some mdpd ("multiple devices per driver") drivers register several
    // catalog device entries under the SAME binary - confirmed live:
    // indi_qhy.xml lists both "QHY CCD" and "Orion SSAG" for
    // indi_qhy_ccd. The catalog alone can't tell which of them the server
    // is actually about to run (picking the first match would be an
    // alphabetical accident, not a real answer - this is exactly how
    // starting "QHY CCD" ended up reported as "Orion SSAG"), so the right
    // entry is only resolved after the fact, from the live bus (same
    // technique as queryActiveIndiDrivers(), via DRIVER_INFO.DRIVER_EXEC -
    // available as soon as the driver registers, no need to wait for an
    // actual device connection). A 500ms delay, same as reloadIndiDriver()
    // already uses, gives it time to show up.
    QTimer::singleShot(500, this, [this, pDriver]()
    {
        resolveIndiDeviceNames(pDriver, [this, pDriver](QStringList deviceNames)
        {
            bool resolved = false;
            for (const QString &device : deviceNames)
            {
                const IndiDriverInfo *best = bestCatalogMatchForLiveName(device);
                if (!best) continue;
                bool alreadyThere = std::find_if(_activeIndiDrivers.begin(), _activeIndiDrivers.end(),
                                                 [&](const IndiDriverInfo & d)
                {
                    return d.binary == best->binary && d.label == best->label;
                }) != _activeIndiDrivers.end();
                if (!alreadyThere)
                {
                    IndiDriverInfo entry = *best;
                    entry.liveName = device;
                    _activeIndiDrivers.append(entry);
                    mLogger->info("Resolved started driver " + pDriver + " as live device " + device + " -> catalog entry " + best->label);
                    resolved = true;
                }
            }
            if (resolved)
                updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
            else
                mLogger->warning("Could not resolve which catalog entry driver " + pDriver + " actually started as");
        });
    });
}
void Controller::stopIndiDriver(const QString &pDriver)
{
    int fd = ::open("/tmp/ostserverIndiFIFO", O_WRONLY | O_NONBLOCK);
    if (fd < 0)
    {
        mLogger->error("Cannot stop driver " + pDriver + ": FIFO not available (" + QString::fromLocal8Bit(strerror(errno)) + ")");
        return;
    }
    QByteArray cmd = ("stop " + pDriver + "\n").toLocal8Bit();
    ::write(fd, cmd.constData(), cmd.size());
    ::close(fd);

    // Same staleness guard as stopIndi() - an indi_getprop query already
    // in flight since before this stop would otherwise still be able to
    // resurrect this exact entry a moment later.
    ++_indiGeneration;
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
    QTimer::singleShot(500, this, [this, pDriver]()
    {
        startIndiDriver(pDriver);
    });
    mLogger->info("Reload requested for driver: " + pDriver);
}

// Resolves a driver binary (what YL/YR/YS/YC/YD identify a driver by, same
// as controllerdata.indidrivers' own "binary" field) to the live INDI
// device name(s) it is actually running under on the bus right now - not
// the same string for mdpd ("multiple devices per driver") drivers, which
// rename themselves to "<catalog label> <model>" once connected to real
// hardware (see queryActiveIndiDrivers()'s own comment for the confirmed
// example: indi_qhy_ccd → "QHY CCD QHYminiCam8M"). Queried live via
// DRIVER_INFO.DRIVER_EXEC rather than reused from _activeIndiDrivers,
// which only ever stores the generic catalog label, not the live name
// CONNECTION.CONNECT/DISCONNECT actually needs. A driver can in principle
// expose more than one device at once (mdpd), hence a list.
// Async (issue #273): indi_getprop's own bus-query timeout is up to 2s,
// and the old waitForFinished(4000) blocked this whole process's event
// loop - every websocket client, the systemwatcher tick, everything -
// for as long as that took. QProcess::finished() + deleteLater() instead,
// callback fires once the output is actually ready.
void Controller::resolveIndiDeviceNames(const QString &pDriver, std::function<void(QStringList)> callback)
{
    QProcess *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [proc, pDriver, callback](int, QProcess::ExitStatus)
    {
        QStringList names;
        for (const QString &line : QString(proc->readAllStandardOutput()).split('\n'))
        {
            QString trimmed = line.trimmed();
            if (trimmed.isEmpty()) continue;

            int eq = trimmed.indexOf('=');
            if (eq < 0) continue;
            if (trimmed.mid(eq + 1).trimmed() != pDriver) continue;

            QString deviceName = trimmed.left(eq).section('.', 0, 0);
            if (!deviceName.isEmpty() && !names.contains(deviceName)) names << deviceName;
        }
        proc->deleteLater();
        callback(names);
    });
    proc->start("indi_getprop", {"-t", "2", "*.DRIVER_INFO.DRIVER_EXEC"});
}

void Controller::connectIndiDriver(const QString &pDriver)
{
    resolveIndiDeviceNames(pDriver, [this, pDriver](QStringList devices)
    {
        if (devices.isEmpty())
        {
            mLogger->warning("Cannot connect " + pDriver + ": no live INDI device found for it");
            return;
        }
        for (const QString &device : devices)
        {
            // Fire-and-forget (issue #273) - nothing here waits on the
            // switch actually flipping, same as the rest of this flow;
            // startDetached() never blocks the caller at all.
            QProcess::startDetached("indi_setprop", {"-t", "2", device + ".CONNECTION.CONNECT=On"});
            mLogger->info("Sent connect command for device: " + device);
        }
    });
}

void Controller::disconnectIndiDriver(const QString &pDriver)
{
    resolveIndiDeviceNames(pDriver, [this, pDriver](QStringList devices)
    {
        if (devices.isEmpty())
        {
            mLogger->warning("Cannot disconnect " + pDriver + ": no live INDI device found for it");
            return;
        }
        for (const QString &device : devices)
        {
            QProcess::startDetached("indi_setprop", {"-t", "2", device + ".CONNECTION.DISCONNECT=On"});
            mLogger->info("Sent disconnect command for device: " + device);
        }
    });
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
// same live device name. Shared by queryActiveIndiDrivers() (orphaned
// indiserver recovery) and startIndiDriver()'s own delayed resolution for
// an ambiguous binary (see there).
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

// Async (issue #273): used to block this whole process's event loop for
// up to indi_getprop's own 4s ceiling, on every systemwatcher tick.
// _queryActiveIndiDriversInFlight skips a call that would otherwise
// overlap a still-running one - two overlapping queries finishing out of
// order could race on _activeIndiDrivers, the later-finishing one
// winning even if it was actually the older query.
void Controller::queryActiveIndiDrivers()
{
    if (_queryActiveIndiDriversInFlight) return;
    _queryActiveIndiDriversInFlight = true;
    const qint64 generation = _indiGeneration;

    QProcess *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc, generation](int, QProcess::ExitStatus)
    {
        QList<IndiDriverInfo> freshList;
        // indi_getprop -t <N> can print the same property more than once
        // during its observation window - dedupe by live device name.
        QSet<QString> seenLiveNames;

        for (const QString &line : QString(proc->readAllStandardOutput()).split('\n'))
        {
            QString trimmed = line.trimmed();
            if (trimmed.isEmpty()) continue;

            QString deviceLabel = trimmed.section('.', 0, 0);
            if (deviceLabel.isEmpty()) continue;
            if (seenLiveNames.contains(deviceLabel)) continue;
            seenLiveNames.insert(deviceLabel);

            const IndiDriverInfo *best = bestCatalogMatchForLiveName(deviceLabel);
            if (best)
            {
                // No per-driver log here - this now runs on every systemwatcher
                // tick as a routine resync, not a one-off recovery, and the
                // resulting list already reaches the front through the
                // updateControllerData() call below.
                IndiDriverInfo entry = *best;
                entry.liveName = deviceLabel;
                freshList.append(entry);
            }
            else
            {
                mLogger->warning("Active driver not found in XML registry: " + deviceLabel);
            }
        }

        // indi_getprop's own output order isn't stable across calls (follows
        // indiserver's internal device map, not registration order), and this
        // now runs on every systemwatcher tick - sort by label so the UI list
        // doesn't visibly reshuffle itself on every refresh.
        std::sort(freshList.begin(), freshList.end(),
                  [](const IndiDriverInfo & a, const IndiDriverInfo & b)
        {
            return a.label < b.label;
        });

        proc->deleteLater();
        _queryActiveIndiDriversInFlight = false;

        // Confirmed live (issue #272/#273): a stop/kill that happened
        // while this query was already in flight already cleared
        // _activeIndiDrivers and pushed an empty list authoritatively -
        // applying this now-stale result on top of that would silently
        // resurrect "ghost" drivers that were just correctly removed.
        if (generation != _indiGeneration) return;

        _activeIndiDrivers = freshList;
        updateControllerData("indiactivedrivers", activeIndiDriversToVariant());
    });
    proc->start("indi_getprop", {"-t", "2", "*.CONNECTION.CONNECT"});
}

// Raw OS-level inventory of every indiserver/indi_* process actually
// running on the machine, orphaned or not - deliberately independent of
// _indiserver mode and of the bus-level indiactivedrivers (queryActiveIndiDrivers(),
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
        setIndiServerState(false);
        _indiPid = 0;
    }
    // Invalidate any indi_getprop query already in flight from before this
    // kill (same staleness race as stopIndi()/stopIndiDriver() - see
    // queryActiveIndiDrivers()'s own comment) before starting the fresh
    // one below, so an older result can't win and resurrect what was
    // just killed.
    ++_indiGeneration;
    // Either way, resync the bus-level active-drivers list: a killed driver
    // process drops off it, a killed indiserver takes the whole bus with it
    // (indi_getprop then just finds nothing to report).
    queryActiveIndiDrivers();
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
        return;
    }
    if (modules.size() > 1)
    {
        logError("Controller::onInterModuleRequest - problem finding module : %1 %2 ", {event.mod, modules.size()});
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
                    QProcess iw;
                    iw.start("iw", {"dev", iface, "link"});
                    if (iw.waitForFinished(1000) && iw.exitCode() == 0)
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
        data["usb"] = usbDevices;
    }

    // --- INDI server ---
    // "N": OST has no event of its own for a server it doesn't own, so
    // pgrep here is the only way to know it's even still there.
    // "Y": start/stop/reload/kill already push indiactivedrivers live right
    // where they happen, but nothing catches a driver dying on its own or a
    // process killed out of band (the OS-level taskmanager, issue #272) -
    // so the bus itself gets resynced here too rather than trusting those
    // push events alone to stay exhaustive.
    if (_indiserver == "N")
    {
        QProcess pgrep;
        pgrep.start("pgrep", {"-x", "indiserver"});
        pgrep.waitForFinished(1000);
        const bool running = (pgrep.exitCode() == 0);
        data["indiserverrunning"] = running;
        if (running)
        {
            queryActiveIndiDrivers();
        }
        else if (!_activeIndiDrivers.isEmpty())
        {
            _activeIndiDrivers.clear();
            updateControllerData("indiactivedrivers", QVariantList());
        }
    }
    else if (_indiserver == "Y" && _indiPid > 0)
    {
        queryActiveIndiDrivers();
    }

    // --- INDI OS-level process inventory (diagnostic taskmanager) ---
    // Unconditional, unlike the indiserverrunning block above - useful in
    // every _indiserver mode, see scanIndiOsProcesses()'s own comment.
    data["indiosprocesses"] = scanIndiOsProcesses();

    updateControllerData("systemwatcher", data);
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
    QString sql = "UPDATE USERS SET PW='" + pw + "' WHERE LOGIN='ADMIN';";
    if (!query.exec(sql))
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
