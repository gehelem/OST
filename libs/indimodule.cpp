#include <QtCore>
#include <basedevice.h>
#include "indimodule.h"
#include "version.cc"
#include <common.h>
#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <unistd.h>
#endif

// The fixed lists of device-related INDI properties giveMeMountControls()/
// giveMeAFocuser() mirror (issue #284) - see their own comments
// (indimodule.h) for why this is restricted rather than generic like
// IndiPanel's own mirroring. Both lists are a mix of switch and number
// (confirmed in libindi's inditelescope.h/.cpp and
// indifocuserinterface.cpp respectively) - createMountControlProperties()/
// createFocusControlProperties() below each handle both.
static const QStringList MOUNT_CONTROL_PROPERTIES =
{
    "TELESCOPE_MOTION_NS", "TELESCOPE_MOTION_WE", "TELESCOPE_PARK", "TELESCOPE_HOME", "TELESCOPE_SLEW_RATE",
    "TELESCOPE_ABORT_MOTION",
    // EQUATORIAL_EOD_COORD is IP_RW - unlike every other property in this
    // list it is not purely a control, writing to it commands a real
    // goto/slew (confirmed in libindi's inditelescope.cpp). Mirrored the
    // same way regardless: the driver is the authority on what a write
    // means, same principle as the rest of this list.
    "EQUATORIAL_EOD_COORD",
    // TELESCOPE_PIER_SIDE is IP_RO (just reported by the driver, never
    // written) - conditional on the driver's own HasPierSide().
    "TELESCOPE_PIER_SIDE",
    // TELESCOPE_TRACK_STATE (switch, TRACK_ON/TRACK_OFF, IP_RW,
    // ISR_1OFMANY, always defined - confirmed in inditelescope.cpp) -
    // added to retire parkmanager's own redundant "mountstate.tracking"
    // mirror of it (issue #284).
    "TELESCOPE_TRACK_STATE"
};
static const QStringList FOCUSER_CONTROL_PROPERTIES =
{
    "FOCUS_MOTION", "ABS_FOCUS_POSITION", "REL_FOCUS_POSITION", "FOCUS_MAX", "FOCUS_SYNC",
    "FOCUS_ABORT_MOTION", "FOCUS_REVERSE_MOTION", "FOCUS_BACKLASH_TOGGLE", "FOCUS_BACKLASH_STEPS",
    "FOCUS_SPEED", "FOCUS_TIMER"
};
// CCD_TEMPERATURE/CCD_TEMPERATURE_RAMP/CCD_BINNING/CCD_ABORT_EXPOSURE/
// CCD_FRAME/CCD_FRAME_RESET are all defined by indibase itself (indiccd.h/
// indiccdchip.h), identical on every CCD driver. CCD_CONTROLS (+ its
// CCD_CONTROLS_MODE auto-switch companion) is where ZWO/PlayerOne/SVBony
// bundle every vendor-specific gain/offset/noise-reduction knob their SDK
// exposes (confirmed in indi-3rdparty's asi_base.cpp/playerone_base.cpp/
// svbony_base.cpp) - mirrored whole rather than enumerated, exactly like
// TELESCOPE_HOME's own variable Find/Set/Go element set, so whatever that
// connected camera's own driver happens to define just shows up. Some
// drivers (QHY, Touptek's Offset, the stock CCD Simulator) instead split
// gain/offset into their own standalone property under a name that isn't
// fixed across vendors (CCD_GAIN/CCD_OFFSET today, something else
// tomorrow) - rather than whitelisting every name seen so far, those are
// caught generically by isCameraControlProperty() scanning any other
// number property for a "gain"/"offset"-named element, same principle as
// Ekos/KStars' own Camera::registerProperty() (issue #361). CCD_AMP_GLOW/
// READ_MODE and other, less common vendor-standalone knobs are still not
// covered.
static const QStringList CAMERA_CONTROL_PROPERTIES =
{
    "CCD_TEMPERATURE", "CCD_TEMPERATURE_RAMP", "CCD_BINNING", "CCD_ABORT_EXPOSURE",
    "CCD_FRAME", "CCD_FRAME_RESET", "CCD_CONTROLS", "CCD_CONTROLS_MODE"
};

// Returns true if the name or the label of an INDI number element is
// equal to `key` ("gain" or "offset"). The comparison ignores case.
// isCameraControlProperty() and requestCapture() both use this rule.
static bool isCameraNumberElement(const char *eltName, const char *eltLabel, const char *key)
{
    return QString::fromLocal8Bit(eltName).compare(key, Qt::CaseInsensitive) == 0 ||
           QString::fromLocal8Bit(eltLabel).compare(key, Qt::CaseInsensitive) == 0;
}

// GlobalDatastore's "equipments" grid is one row per device (name/device/
// role), several rows sharing one rig name and possibly one role - see
// Controller::equipmentDevices() for the same scan on the C++ side that
// starts a rig. Sets pFound once any row of pEquipmentName is seen (even
// with no row of pRole, so callers can still warn on an unknown rig name).
// A rig can have several devices of the same role on purpose now (nothing
// caps it at one camera any more) - there is no safe way to guess which
// one a given module instance wants, so more than one match sets
// pAmbiguous and returns "" instead of picking one: the caller logs a
// warning and leaves the role for the user to set directly on the module.
static QString equipmentRoleDevice(Basemodule *pGlobalDatastore, const QString &pEquipmentName, const QString &pRole,
                                    bool &pFound, bool &pAmbiguous)
{
    QString device;
    int count = 0;
    int size = pGlobalDatastore->getGridSize("equipments");
    for (int i = 0; i < size; i++)
    {
        if (pGlobalDatastore->getGridString("equipments", "name", i) != pEquipmentName) continue;
        pFound = true;
        if (pGlobalDatastore->getGridString("equipments", "role", i) != pRole) continue;
        if (count == 0) device = pGlobalDatastore->getGridString("equipments", "device", i);
        count++;
    }
    pAmbiguous = count > 1;
    return pAmbiguous ? QString() : device;
}

IndiModule::IndiModule(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : Basemodule(name, label, profile, availableModuleLibs)
{
    setVerbose(false);
    //_moduletype = "IndiModule";
    loadOstPropertiesFromFile(":indimodule.json");

    mCaptureTimeoutTimer = new QTimer(this);
    mCaptureTimeoutTimer->setSingleShot(true);
    connect(mCaptureTimeoutTimer, &QTimer::timeout, this, &IndiModule::onCaptureTimeout);

    setMetadata("baseindiGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("baseindiGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("baseindiGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("baseindiVersion", QString::fromStdString(Version::GIT_TAG));


    OST::LovString* ls = new OST::LovString("DRIVER_INTERFACE-TELESCOPE_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-TELESCOPE_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-GENERAL_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-GENERAL_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-CCD_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-CCD_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-GUIDER_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-GUIDER_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-FOCUSER_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-FOCUSER_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-FILTER_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-FILTER_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-GPS_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-GPS_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-WEATHER_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-WEATHER_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-DOME_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-DOME_INTERFACE", ls);
    ls = new OST::LovString("DRIVER_INTERFACE-AUX_INTERFACE");
    createGlobLov("DRIVER_INTERFACE-AUX_INTERFACE", ls);

    QTimer *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &IndiModule::connectIndiTimer);
    timer->start(2000);

    getEltBool("devicesactions", "condevs")->setValue(false, false);
    getEltBool("devicesactions", "discondevs" )->setValue(false, false);

}
/**
 * @brief INDI module event handler (Hook 2/3)
 *
 * Override of Basemodule's hook. Called automatically by the orchestrator
 * after onExternalEventBase() and before onExternalEventCustom().
 *
 * NO need to call parent - orchestration is automatic!
 */
bool IndiModule::onExternalEventIndi(OST::ExtEvent event)
{
    //qDebug() << "IndiModule::onExternalEventIndi event = " << OST::ExtEvToString(event.ev) << " p=" << event.prpkey << " e=" <<
    //         event.eltkey << " l=" << event.lovkey << " i=" << event.line;

    QJsonObject o = event.data["m"].toObject()[this->getModuleName()].toObject();
    QJsonObject p = o["p"].toObject();
    QJsonObject e = p[event.prpkey].toObject()["e"].toObject();

    // giveMeMountControls() (issue #284) - forward a click on one of the
    // mirrored mount-control properties straight to the mount's own INDI
    // property via the native INDI client API (dp.getSwitch()/getNumber() +
    // sendNewSwitch()/sendNewNumber()), NOT sendModNewSwitch()/Number():
    // those helpers hardcode their own exclusivity handling (forces every
    // element OFF first whenever the property's rule is ISR_1OFMANY),
    // which would clear every element on a property such as TELESCOPE_PARK
    // or TELESCOPE_SLEW_RATE when asked to turn one OFF, breaking the
    // always-exactly-one-selected invariant those drivers expect. Only
    // ever forwards the states/values the event actually carries and lets
    // the driver own the rest, same principle already applied for INDI's
    // own dynamic constraints elsewhere (indipanel). Kept separate from
    // the focuser block below - see createMountControlProperties()'s own
    // comment for why mount and focuser stay decorrelated throughout this
    // mechanism.
    if (mWantMountControls && (event.ev == OST::ExtEvType::SV || event.ev == OST::ExtEvType::SA))
    {
        QString mount = getString("devices", "mount");
        QString matchedName;
        for (const QString &name : MOUNT_CONTROL_PROPERTIES)
        {
            if (event.prpkey == name)
            {
                matchedName = name;
                break;
            }
        }
        if (!matchedName.isEmpty())
        {
            INDI::BaseDevice dp = getDevice(mount.toStdString().c_str());
            if (!dp.isValid())
            {
                logError("%1 - Unable to find %2 device. Aborting.", {QString("onExternalEventIndi"), mount});
                return true;
            }
            INDI::PropertySwitch sw = dp.getSwitch(matchedName.toStdString().c_str());
            if (sw.isValid())
            {
                if (event.ev == OST::ExtEvType::SV)
                {
                    for (std::size_t i = 0; i < sw.size(); i++)
                        if (strcmp(sw[i].getName(), event.eltkey.toStdString().c_str()) == 0)
                            sw[i].setState(e.begin().value().toBool() ? ISS_ON : ISS_OFF);
                }
                else // SA
                {
                    for (std::size_t i = 0; i < sw.size(); i++)
                    {
                        QString eltName = QString::fromLocal8Bit(sw[i].getName());
                        if (!e.contains(eltName)) continue;
                        sw[i].setState(e.value(eltName).toBool() ? ISS_ON : ISS_OFF);
                    }
                }
                sendNewSwitch(sw);
                return true;
            }
            INDI::PropertyNumber np = dp.getNumber(matchedName.toStdString().c_str());
            if (np.isValid())
            {
                if (event.ev == OST::ExtEvType::SV)
                {
                    for (std::size_t i = 0; i < np.size(); i++)
                        if (strcmp(np[i].getName(), event.eltkey.toStdString().c_str()) == 0)
                            np[i].setValue(e.begin().value().toDouble());
                }
                else // SA
                {
                    for (std::size_t i = 0; i < np.size(); i++)
                    {
                        QString eltName = QString::fromLocal8Bit(np[i].getName());
                        if (!e.contains(eltName)) continue;
                        np[i].setValue(e.value(eltName).toDouble());
                    }
                }
                sendNewNumber(np);
                return true;
            }
            logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("onExternalEventIndi"), mount, matchedName});
            return true;
        }
    }

    // giveMeAFocuser() (issue #284) - same principle as the mount block
    // above, just for the focuser's own switch or number properties (see
    // FOCUSER_CONTROL_PROPERTIES' own comment for why both types).
    if (mWantFocuserControls && (event.ev == OST::ExtEvType::SV || event.ev == OST::ExtEvType::SA))
    {
        QString focuser = getString("devices", "focuser");
        QString matchedName;
        for (const QString &name : FOCUSER_CONTROL_PROPERTIES)
        {
            if (event.prpkey == name)
            {
                matchedName = name;
                break;
            }
        }
        if (!matchedName.isEmpty())
        {
            INDI::BaseDevice dp = getDevice(focuser.toStdString().c_str());
            if (!dp.isValid())
            {
                logError("%1 - Unable to find %2 device. Aborting.", {QString("onExternalEventIndi"), focuser});
                return true;
            }
            INDI::PropertySwitch sw = dp.getSwitch(matchedName.toStdString().c_str());
            if (sw.isValid())
            {
                if (event.ev == OST::ExtEvType::SV)
                {
                    for (std::size_t i = 0; i < sw.size(); i++)
                        if (strcmp(sw[i].getName(), event.eltkey.toStdString().c_str()) == 0)
                            sw[i].setState(e.begin().value().toBool() ? ISS_ON : ISS_OFF);
                }
                else // SA
                {
                    for (std::size_t i = 0; i < sw.size(); i++)
                    {
                        QString eltName = QString::fromLocal8Bit(sw[i].getName());
                        if (!e.contains(eltName)) continue;
                        sw[i].setState(e.value(eltName).toBool() ? ISS_ON : ISS_OFF);
                    }
                }
                sendNewSwitch(sw);
                return true;
            }
            INDI::PropertyNumber np = dp.getNumber(matchedName.toStdString().c_str());
            if (np.isValid())
            {
                if (event.ev == OST::ExtEvType::SV)
                {
                    for (std::size_t i = 0; i < np.size(); i++)
                        if (strcmp(np[i].getName(), event.eltkey.toStdString().c_str()) == 0)
                            np[i].setValue(e.begin().value().toDouble());
                }
                else // SA
                {
                    for (std::size_t i = 0; i < np.size(); i++)
                    {
                        QString eltName = QString::fromLocal8Bit(np[i].getName());
                        if (!e.contains(eltName)) continue;
                        np[i].setValue(e.value(eltName).toDouble());
                    }
                }
                sendNewNumber(np);
                return true;
            }
            logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("onExternalEventIndi"), focuser, matchedName});
            return true;
        }
    }

    // giveMeCameraControls() - same principle as the mount/focuser blocks
    // above, on the "camera" device (see CAMERA_CONTROL_PROPERTIES' own
    // comment for why both switch and number properties are mirrored).
    if (mWantCameraControls && (event.ev == OST::ExtEvType::SV || event.ev == OST::ExtEvType::SA))
    {
        QString camera = getString("devices", "camera");
        // Accept the fixed list and mLastCameraControlProperties. The
        // second list contains the gain/offset properties found by
        // isCameraControlProperty() (CCD_OFFSET, CCD_GAIN...). They are
        // not in the fixed list.
        QString matchedName;
        if (CAMERA_CONTROL_PROPERTIES.contains(event.prpkey) || mLastCameraControlProperties.contains(event.prpkey))
            matchedName = event.prpkey;
        if (!matchedName.isEmpty())
        {
            INDI::BaseDevice dp = getDevice(camera.toStdString().c_str());
            if (!dp.isValid())
            {
                logError("%1 - Unable to find %2 device. Aborting.", {QString("onExternalEventIndi"), camera});
                return true;
            }
            INDI::PropertySwitch sw = dp.getSwitch(matchedName.toStdString().c_str());
            if (sw.isValid())
            {
                if (event.ev == OST::ExtEvType::SV)
                {
                    for (std::size_t i = 0; i < sw.size(); i++)
                        if (strcmp(sw[i].getName(), event.eltkey.toStdString().c_str()) == 0)
                            sw[i].setState(e.begin().value().toBool() ? ISS_ON : ISS_OFF);
                }
                else // SA
                {
                    for (std::size_t i = 0; i < sw.size(); i++)
                    {
                        QString eltName = QString::fromLocal8Bit(sw[i].getName());
                        if (!e.contains(eltName)) continue;
                        sw[i].setState(e.value(eltName).toBool() ? ISS_ON : ISS_OFF);
                    }
                }
                sendNewSwitch(sw);
                return true;
            }
            INDI::PropertyNumber np = dp.getNumber(matchedName.toStdString().c_str());
            if (np.isValid())
            {
                if (event.ev == OST::ExtEvType::SV)
                {
                    for (std::size_t i = 0; i < np.size(); i++)
                        if (strcmp(np[i].getName(), event.eltkey.toStdString().c_str()) == 0)
                            np[i].setValue(e.begin().value().toDouble());
                }
                else // SA
                {
                    for (std::size_t i = 0; i < np.size(); i++)
                    {
                        QString eltName = QString::fromLocal8Bit(np[i].getName());
                        if (!e.contains(eltName)) continue;
                        np[i].setValue(e.value(eltName).toDouble());
                    }
                }
                sendNewNumber(np);
                return true;
            }
            logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("onExternalEventIndi"), camera, matchedName});
            return true;
        }
    }

    if (event.ev == OST::ExtEvType::SV)
    {

        QVariantMap eltval;
        eltval["value"] = e.begin().value().toVariant();
        if (event.prpkey == "imgparms" && event.eltkey == "stretch")
        {
            onStretchModeChanged();
        }
        if (event.prpkey == "serveractions" && event.eltkey == "conserv" && eltval["value"].toBool())
        {
            getProperty(event.prpkey)->setState(OST::Busy, true);
            // connectIndi()/disconnectIndi() already update the conserv/
            // disconserv switches themselves, from the actual resulting
            // connection state - not repeated here.
            getProperty(event.prpkey)->setState(connectIndi() ? OST::Ok : OST::Error, true);
            return true;
        }
        if (event.prpkey == "serveractions" && event.eltkey == "disconserv" && eltval["value"].toBool())
        {
            getProperty(event.prpkey)->setState(OST::Busy, true);
            getProperty(event.prpkey)->setState(disconnectIndi() ? OST::Ok : OST::Error, true);
            return true;
        }
        if (event.prpkey == "optic")
        {
            if (event.eltkey == "optic")
                applyOptic(eltval["value"].toString());
            else
            {
                getEltString("optic", "optic")->setValue("", true);
                setFocalLengthAndDiameter(); // Mandatory for simulators to work
            }
        }
        if (event.prpkey == "location")
        {
            if (event.eltkey == "location")
                applyLocation(eltval["value"].toString());
            else
                getEltString("location", "location")->setValue("", true);
        }

        if (event.prpkey == "devices"  && event.eltkey == "equipments")
            applyEquipmentSet(eltval["value"].toString());

        // Switching "devices"."camera" directly (not through "equipments"
        // above, which disconnects/reconnects INDI and gets a fresh
        // newProperty() sweep for free) - reset this module's own mirror
        // of the previous camera's controls and reload it for the new one,
        // which may already be connected and so never fires newProperty()
        // again for properties it already defined.
        if (mWantCameraControls && event.prpkey == "devices" && event.eltkey == "camera")
        {
            QString newCamera = eltval["value"].toString();
            if (newCamera != mLastCameraDevice)
            {
                if (!mLastCameraDevice.isEmpty())
                {
                    // createCameraControlProperties() stores each mirrored
                    // property under its bare INDI property name, not
                    // prefixed by device name - delete by the same keys it
                    // was actually created under (mLastCameraControlProperties,
                    // not the static whitelist - see its own comment).
                    for (const QString &name : mLastCameraControlProperties)
                        deleteOstProperty(name);
                    mLastCameraControlProperties.clear();
                }
                INDI::BaseDevice dp = getDevice(newCamera.toStdString().c_str());
                if (dp.isValid())
                {
                    // Scan every property the device actually defines, not
                    // just the fixed CAMERA_CONTROL_PROPERTIES names - INDI
                    // never re-fires newProperty() for an already-connected
                    // device, so this is the only place a vendor's own
                    // standalone gain/offset property (e.g. Touptek's
                    // CCD_OFFSET, matched generically by
                    // isCameraControlProperty(), issue #361) gets picked up
                    // when the camera was already connected before being
                    // selected here.
                    for (const auto &p : dp.getProperties())
                    {
                        QString matchedName;
                        if (isCameraControlProperty(p, matchedName))
                            createCameraControlProperties(p, matchedName);
                    }
                }
                mLastCameraDevice = newCamera;
            }
        }

        // Same principle as the camera block above, for mount/focuser -
        // previously missing entirely, so switching either one directly
        // (not through "equipments") left the old device's mirrored
        // controls stuck in the datastore forever and never mirrored the
        // new device's.
        if (mWantMountControls && event.prpkey == "devices" && event.eltkey == "mount")
        {
            QString newMount = eltval["value"].toString();
            if (newMount != mLastMountDevice)
            {
                if (!mLastMountDevice.isEmpty())
                {
                    for (const QString &name : MOUNT_CONTROL_PROPERTIES)
                        deleteOstProperty(name);
                }
                INDI::BaseDevice dp = getDevice(newMount.toStdString().c_str());
                if (dp.isValid())
                {
                    for (const QString &name : MOUNT_CONTROL_PROPERTIES)
                    {
                        INDI::Property p = dp.getProperty(name.toStdString().c_str());
                        if (p.isValid())
                            createMountControlProperties(p, name);
                    }
                }
                mLastMountDevice = newMount;
            }
        }

        if (mWantFocuserControls && event.prpkey == "devices" && event.eltkey == "focuser")
        {
            QString newFocuser = eltval["value"].toString();
            if (newFocuser != mLastFocuserDevice)
            {
                if (!mLastFocuserDevice.isEmpty())
                {
                    for (const QString &name : FOCUSER_CONTROL_PROPERTIES)
                        deleteOstProperty(name);
                }
                INDI::BaseDevice dp = getDevice(newFocuser.toStdString().c_str());
                if (dp.isValid())
                {
                    for (const QString &name : FOCUSER_CONTROL_PROPERTIES)
                    {
                        INDI::Property p = dp.getProperty(name.toStdString().c_str());
                        if (p.isValid())
                            createFocusControlProperties(p, name);
                    }
                }
                mLastFocuserDevice = newFocuser;
            }
        }

        // Same principle as the focuser block above, for the filter wheel -
        // just FILTER_SLOT itself, rebuilt with a LOV freshly read from the
        // new device's own FILTER_NAME (createFilterControlProperties()'s
        // own comment).
        if (mWantFilterControls && event.prpkey == "devices" && event.eltkey == "filter")
        {
            QString newFilter = eltval["value"].toString();
            if (newFilter != mLastFilterDevice)
            {
                if (!mLastFilterDevice.isEmpty())
                    deleteOstProperty("FILTER_SLOT");
                INDI::BaseDevice dp = getDevice(newFilter.toStdString().c_str());
                if (dp.isValid())
                {
                    INDI::Property p = dp.getProperty("FILTER_SLOT");
                    if (p.isValid())
                        createFilterControlProperties(p, "FILTER_SLOT");
                }
                mLastFilterDevice = newFilter;
            }
        }

        if (event.prpkey == "devicesactions")
        {
            if (!isServerConnected())
            {
                logWarning("%1 - Indi server not connected", {QString("onExternalEventIndi")});
                getProperty(event.prpkey)->setState(OST::Error, true);
                return true;
            }

            if (event.eltkey == "condevs" && eltval["value"].toBool())
            {
                getProperty(event.prpkey)->setState(OST::Busy, true);
                if (connectAllDevices()) getProperty(event.prpkey)->setState(OST::Ok, true);
                else getProperty(event.prpkey)->setState(OST::Error, true);
                getEltBool("devicesactions", "condevs")->setValue(true, false);
                getEltBool("devicesactions", "discondevs" )->setValue(false, true);
                return true;
            }
            if (event.eltkey == "discondevs" && eltval["value"].toBool())
            {
                getProperty(event.prpkey)->setState(OST::Busy, true);
                if (disconnectAllDevices()) getProperty(event.prpkey)->setState(OST::Ok, true);
                else getProperty(event.prpkey)->setState(OST::Error, true);
                getEltBool("devicesactions", "condevs")->setValue(false, false);
                getEltBool("devicesactions", "discondevs" )->setValue(true, true);
                return true;
            }
            if (event.eltkey == "loadconfs"  && eltval["value"].toBool())
            {
                getProperty(event.prpkey)->setState(OST::Busy, true);
                getEltBool("devicesactions", "loadconfs")->setValue(true, true);
                if (loadDevicesConfs()) getProperty(event.prpkey)->setState(OST::Ok, true);
                else getProperty(event.prpkey)->setState(OST::Error, true);
                getEltBool("devicesactions", "loadconfs" )->setValue(false, true);
                return true;
            }
        }

    }

    if (event.ev == OST::ExtEvType::J2 && event.prpkey == "devices")
    {
        refreshDeviceslovs();
    }
    return true;

}
void IndiModule::connectIndiTimer()
{
    if (isServerConnected() || mIndiManualDisconnect)
    {
        return;
    }
    connectIndi();
}

void IndiModule::newDevice(INDI::BaseDevice dp)
{
    //logDebug("IndiModule::newDevice %1", {dp.getDeviceName()});
    // A device is defined here before it has necessarily been sent any
    // of its own properties yet - trying to connect it right away is too
    // early almost every time (its CONNECTION switch doesn't exist on
    // this object yet, logging a spurious error for every device on
    // every connect). newProperty() below does the actual connect
    // attempt, once CONNECTION itself is the property that just arrived.
    refreshDeviceslovs();

    // Startup race (confirmed with gdb, 2026-12-18): Controller::loadConf()
    // calls applyOptic()/setFocalLengthAndDiameter() synchronously while
    // replaying a saved configuration, from the Controller constructor -
    // before this module's own INDI client has processed a single
    // newDevice() callback, so that very first SCOPE_INFO push always
    // fails ("sendModNewNumber - Unable to find <device> device.
    // Aborting.") and nothing ever retried it afterwards. Retry on every
    // device definition instead - retryFocalLengthAndDiameterIfReady()
    // checks the device/property are actually there before attempting
    // the push, so this stays a silent no-op until they are, rather than
    // logging an error on every guess that was always going to miss.
    // Deferred like refreshDeviceslovs() above - this runs on the INDI
    // client thread (issue #294), not the main thread the datastore/INDI
    // calls inside it assume.
    invokeOnMainThread([this]() { retryFocalLengthAndDiameterIfReady(); });

    onNewDevice(dp);
}
void IndiModule::removeDevice(INDI::BaseDevice dp)
{
    //logDebug("IndiModule::removeDevice %1", {dp.getDeviceName()});
    refreshDeviceslovs();
    onRemoveDevice(dp);
}
// exit_code -1: the server itself went away (indiserver killed/crashed),
// not a disconnect this module asked for - issue #273: ghost devices
// from before such a kill kept reappearing in DRIVER_INTERFACE-* every
// time something else triggered a refresh, since nothing ever told this
// module's own devices.* LOVs that the connection (and whatever it last
// knew about) was no longer trustworthy. refreshDeviceslovs() itself now
// produces an empty result whenever isServerConnected() is false, so
// calling it here clears the slate immediately instead of leaving stale
// entries up until the next unrelated device event, whenever that is.
void IndiModule::serverDisconnected(int exit_code)
{
    refreshDeviceslovs();
    // The underlying INDI client library's own socket-error path (an
    // unexpected drop, exit_code -1) calls this and wipes its device list,
    // but never clears its internal "connected" flag - isServerConnected()
    // keeps reporting true forever after, so connectIndiTimer()'s own
    // polling loop (which only acts while isServerConnected() is false)
    // never retries connectServer() again on its own. Confirmed live: a
    // module stayed permanently unable to find any device after indiserver
    // was killed and restarted, with no further reconnect attempt ever
    // logged. disconnectServer() is the only public call that actually
    // resets that flag, so force it here, deferred to the next event loop
    // iteration since calling it synchronously from inside this same
    // callback (itself invoked from within the library's own error
    // handler) would recurse back into this method before returning.
    if (exit_code == -1)
        QTimer::singleShot(0, this, [this]() { disconnectServer(); });
}
void IndiModule::newProperty(INDI::Property pProperty)
{
    //logDebug("IndiModule::newProperty %1 %2", {pProperty.getDeviceName(), pProperty.getName()});
    // The actual, reliable point to try connecting a device discovered
    // via newDevice() - its CONNECTION switch is guaranteed to exist by
    // the time this fires for it specifically, unlike at newDevice()
    // time (see its own comment). Also covers a device that only gets
    // its CONNECTION property (re)defined well after being first seen.
    if (strcmp(pProperty.getName(), "CONNECTION") == 0)
    {
        INDI::BaseDevice dp = getDevice(pProperty.getDeviceName());
        if (dp.isValid() && !dp.isConnected())
            connectDevice(QString(pProperty.getDeviceName()));
    }

    QString matchedName;
    if (isMountControlProperty(pProperty, matchedName))
        createMountControlProperties(pProperty, matchedName);
    if (isFocusControlProperty(pProperty, matchedName))
        createFocusControlProperties(pProperty, matchedName);
    if (isCameraControlProperty(pProperty, matchedName))
        createCameraControlProperties(pProperty, matchedName);
    if (isFilterControlProperty(pProperty, matchedName))
        createFilterControlProperties(pProperty, matchedName);
    // FILTER_NAME is never mirrored as its own property (see
    // giveMeAFilterWheel()'s own comment) - just watched here to keep
    // FILTER_SLOT's LOV in sync, including the case where it is defined
    // before FILTER_SLOT itself.
    if (mWantFilterControls && QString(pProperty.getDeviceName()) == getString("devices", "filter")
            && QString(pProperty.getName()) == "FILTER_NAME")
        refreshFilterWheelLov();

    // SCOPE_INFO itself is typically defined a little after the device
    // is (newDevice()'s own retry above can still be too early) - retry
    // once more here, still a silent no-op unless this module's own
    // optic/camera device are actually the ones involved and ready.
    // Deferred to the main thread - same reasoning as newDevice()'s own
    // retry above (issue #294).
    if (QString(pProperty.getName()) == "SCOPE_INFO")
        invokeOnMainThread([this]() { retryFocalLengthAndDiameterIfReady(); });

    onNewProperty(pProperty);
}

void IndiModule::updateProperty (INDI::Property property)
{
    //logDebug("IndiModule::updateProperty %1 %2", {property.getDeviceName(), property.getName()});

    // A device's CONNECTION switch changing - by any client, not just this
    // module's own connectDevice()/disconnectDevice() - is the only thing
    // devices.<x>'s LOV (DRIVER_INTERFACE-*, see refreshDeviceslovs()) still
    // cares about once the device itself is already known: newDevice()
    // already refreshes it on first discovery, but a freshly-registered
    // device is necessarily not connected yet at that point (connecting is
    // a separate, later step), so it's excluded there on purpose and never
    // reconsidered again without this. Confirmed live (issue #231): a
    // module already running when another client starts+connects a new
    // camera driver never saw it appear in its own devices.camera choices -
    // "lc-lov create" fired for every loaded module right after the driver
    // started (device not connected yet, correctly excluded), but nothing
    // fired again once it actually connected.
    if (strcmp(property.getName(), "CONNECTION") == 0)
    {
        refreshDeviceslovs();
    }

    // Issue #294 - the actual write onto the shared PropertyMulti in each
    // of these three blocks is deferred onto the main thread, same as
    // createMountControlProperties() defers that property's own
    // construction - getProperty() is re-resolved fresh once the deferred
    // lambda actually runs rather than capturing the raw pointer, so a
    // concurrent delete (removeProperty(), also deferred below) can never
    // leave it dangling.
    QString mountMatchedName;
    if (isMountControlProperty(property, mountMatchedName))
    {
        QString devpro = mountMatchedName;
        if (getStore().contains(devpro))
        {
            QVariantMap values;
            INDI::PropertySwitch s = property;
            INDI::PropertyNumber n = property;
            if (s.isValid())
                for (unsigned int i = 0; i < s.count(); i++) values[s[i].getName()] = (s[i].s == ISS_ON);
            else if (n.isValid())
                for (unsigned int i = 0; i < n.count(); i++) values[n[i].getName()] = n[i].getValue();
            OST::State newState = OST::IntToState(property.getState());
            invokeOnMainThread([this, devpro, values, newState]()
            {
                OST::PropertyMulti* p = getProperty(devpro);
                if (!p) return;
                if (!values.isEmpty()) p->setAll(values);
                if (p->state() != newState) p->setState(newState, true);
            });
        }
    }

    QString focusMatchedName;
    if (isFocusControlProperty(property, focusMatchedName))
    {
        QString devpro = focusMatchedName;
        if (getStore().contains(devpro))
        {
            QVariantMap values;
            INDI::PropertySwitch s = property;
            INDI::PropertyNumber n = property;
            if (s.isValid())
                for (unsigned int i = 0; i < s.count(); i++) values[s[i].getName()] = (s[i].s == ISS_ON);
            else if (n.isValid())
                for (unsigned int i = 0; i < n.count(); i++) values[n[i].getName()] = n[i].getValue();
            OST::State newState = OST::IntToState(property.getState());
            invokeOnMainThread([this, devpro, values, newState]()
            {
                OST::PropertyMulti* p = getProperty(devpro);
                if (!p) return;
                if (!values.isEmpty()) p->setAll(values);
                if (p->state() != newState) p->setState(newState, true);
            });
        }
    }

    QString cameraMatchedName;
    if (isCameraControlProperty(property, cameraMatchedName))
    {
        QString devpro = cameraMatchedName;
        if (getStore().contains(devpro))
        {
            QVariantMap values;
            // Element name -> (min, max). A driver can change the range
            // of a number after the mirror is created. For example,
            // Touptek sets the real gain/offset range only after the
            // camera connects. The mirror must use the new range.
            QMap<QString, QPair<double, double>> ranges;
            INDI::PropertySwitch s = property;
            INDI::PropertyNumber n = property;
            if (s.isValid())
                for (unsigned int i = 0; i < s.count(); i++) values[s[i].getName()] = (s[i].s == ISS_ON);
            else if (n.isValid())
                for (unsigned int i = 0; i < n.count(); i++)
                {
                    values[n[i].getName()] = n[i].getValue();
                    ranges[n[i].getName()] = qMakePair(n[i].getMin(), n[i].getMax());
                }
            OST::State newState = OST::IntToState(property.getState());
            invokeOnMainThread([this, devpro, values, ranges, newState]()
            {
                OST::PropertyMulti* p = getProperty(devpro);
                if (!p) return;
                // Set the range before the values. setAll() rejects a
                // value that is outside the current range.
                for (auto it = ranges.constBegin(); it != ranges.constEnd(); ++it)
                {
                    OST::ElementFloat* f = dynamic_cast<OST::ElementFloat*>(p->getElts()->value(it.key(), nullptr));
                    if (!f) continue;
                    if (f->min() != it.value().first || f->max() != it.value().second)
                        f->setMinMax(it.value().first, it.value().second, true);
                }
                if (!values.isEmpty()) p->setAll(values);
                if (p->state() != newState) p->setState(newState, true);
            });
        }
    }

    QString filterMatchedName;
    if (isFilterControlProperty(property, filterMatchedName))
    {
        QString devpro = filterMatchedName;
        if (getStore().contains(devpro))
        {
            INDI::PropertyNumber n = property;
            QVariantMap values;
            if (n.isValid())
                for (unsigned int i = 0; i < n.count(); i++) values[n[i].getName()] = n[i].getValue();
            OST::State newState = OST::IntToState(property.getState());
            invokeOnMainThread([this, devpro, values, newState]()
            {
                OST::PropertyMulti* p = getProperty(devpro);
                if (!p) return;
                if (!values.isEmpty()) p->setAll(values);
                if (p->state() != newState) p->setState(newState, true);
            });
        }
    }
    // See the same check in newProperty() above - a driver that (re)defines
    // FILTER_NAME once connected (sequencer.cpp/dofassistant.cpp/
    // navigator.cpp each had to catch this independently) must still
    // refresh FILTER_SLOT's LOV here, not just on first definition.
    if (mWantFilterControls && QString(property.getDeviceName()) == getString("devices", "filter")
            && QString(property.getName()) == "FILTER_NAME")
        refreshFilterWheelLov();

    // Issue #276 - generic exposure progress + capture timeout watchdog,
    // only while requestCapture() has one actually outstanding.
    if (mIsImager && mCaptureTimeoutTimer->isActive()
            && QString(property.getDeviceName()) == mCaptureDeviceName)
    {
        if (strcmp(property.getName(), "CCD_EXPOSURE") == 0)
        {
            INDI::PropertyNumber exp = property;
            auto *expW = exp.findWidgetByName("CCD_EXPOSURE_VALUE");
            if (expW && mCaptureExposureSeconds > 0.0)
            {
                double elapsed = mCaptureExposureSeconds - expW->value;
                double pct = 100.0 * elapsed / mCaptureExposureSeconds;
                QString label = "Exposing " + formatCaptureDuration(elapsed) + " / " + formatCaptureDuration(mCaptureExposureSeconds);
                // Issue #294 - these writes land on shared ElementBase
                // objects the main thread may be reading at the same time
                // to serialize the store; deferred via invokeOnMainThread().
                invokeOnMainThread([this, pct, label]()
                {
                    getEltPrg("captureprogress", "exposureprogress")->setPrgValue(pct, true);
                    getEltPrg("captureprogress", "exposureprogress")->setDynLabel(label, true);
                });
            }
        }
        // CCD1: the standard CCD image BLOB property - same detection
        // already done ad hoc per-module against newBLOB() (issue #271),
        // here as the generic "image actually arrived" signal rather
        // than CCD_EXPOSURE reaching IPS_OK, which a hung/failed BLOB
        // transfer could still report without ever delivering anything.
        else if (strcmp(property.getName(), "CCD1") == 0)
        {
            // This callback runs on the module's own INDI client thread
            // (same as newBLOB(), per its own doc comment), but the timer
            // lives on the module's main thread - stop() is a plain
            // method call, not a queued signal, so it must be marshalled
            // explicitly (QObject::killTimer: Timers cannot be stopped
            // from another thread).
            QMetaObject::invokeMethod(mCaptureTimeoutTimer, &QTimer::stop, Qt::QueuedConnection);
            invokeOnMainThread([this]()
            {
                getEltPrg("captureprogress", "exposureprogress")->setPrgValue(0.0, false);
                getEltPrg("captureprogress", "exposureprogress")->setDynLabel("Idle", true);
            });
        }
    }

    onUpdateProperty(property);
}
void IndiModule::removeProperty(INDI::Property property)
{
    //logDebug("IndiModule::removeProperty %1 %2", {property.getDeviceName(), property.getName()});
    // Issue #294 - deleteOstProperty() destroys the PropertyMulti (and
    // cascades to its elements) with no protection against a queued
    // event elsewhere still carrying that same pointer; deferred onto
    // the main thread, same queue as the writes above, so it cannot run
    // ahead of an update already posted for this property.
    QString matchedName;
    if (isMountControlProperty(property, matchedName))
    {
        QString name = matchedName;
        invokeOnMainThread([this, name]() { deleteOstProperty(name); });
    }
    if (isFocusControlProperty(property, matchedName))
    {
        QString name = matchedName;
        invokeOnMainThread([this, name]() { deleteOstProperty(name); });
    }
    if (isCameraControlProperty(property, matchedName))
    {
        QString name = matchedName;
        invokeOnMainThread([this, name]()
        {
            deleteOstProperty(name);
            mLastCameraControlProperties.removeAll(name);
        });
    }
    if (isFilterControlProperty(property, matchedName))
    {
        QString name = matchedName;
        invokeOnMainThread([this, name]() { deleteOstProperty(name); });
    }
    onRemoveProperty(property);
}
// Issue #276 - CCD1 never arrived within exposure duration + 5s margin.
void IndiModule::onCaptureTimeout()
{
    logError("%1 - exposure timeout on %2", {QString("requestCapture"), mCaptureDeviceName});
    getEltPrg("captureprogress", "exposureprogress")->setPrgValue(0.0, false);
    getEltPrg("captureprogress", "exposureprogress")->setDynLabel("Timeout", true);
    setStateEvent(OST::Error, "timeout", "capturetimeout", "exposure timeout");
}
void IndiModule::abortCapture(const QString &reason)
{
    if (!mIsImager) return;
    mCaptureTimeoutTimer->stop();
    getEltPrg("captureprogress", "exposureprogress")->setPrgValue(0.0, false);
    getEltPrg("captureprogress", "exposureprogress")->setDynLabel(reason, true);
    setStateEvent(OST::Error, "capturefailed", "capturefailed", reason);
}
QString IndiModule::formatCaptureDuration(double seconds)
{
    int total = qRound(seconds);
    int m = total / 60;
    int s = total % 60;
    return QString("%1:%2").arg(m).arg(s, 2, 10, QChar('0'));
}

void IndiModule::onNewDevice      (INDI::BaseDevice dp)    {} ;
void IndiModule::onRemoveDevice   (INDI::BaseDevice dp)    {} ;
void IndiModule::onNewProperty    (INDI::Property property) {} ;
void IndiModule::onRemoveProperty (INDI::Property property) {} ;
void IndiModule::onUpdateProperty (INDI::Property property) {} ;

/*!
 * "startup" (indiatstart/devatstart/confsatstart, libs/indimodule.json) -
 * each flag gates the next, same priority Gilles described: no point
 * asking devices to connect if the server itself was never asked to
 * connect (devatstart without indiatstart does nothing), no point loading
 * device configs on devices that were never asked to connect either
 * (confsatstart without devatstart does nothing).
 */
void IndiModule::onAfterInit()
{
    if (!getBool("startup", "indiatstart")) return;
    connectIndi();
    // connectIndi() itself already schedules OnAfterIndiConnectIndiTimer()
    // 500ms out (device enumeration isn't complete the instant
    // connectServer() returns - INDI streams defDevice/defProperty
    // progressively) - OnStartupConnectDevices() rides the same delay
    // rather than acting on a still-empty device list, but is its own
    // separate one-shot: OnAfterIndiConnectIndiTimer() already
    // unconditionally connects every device on *any* connectIndi() call
    // (startup or a later manual reconnect alike) - devatstart/
    // confsatstart must not also change that standing behavior, only
    // decide what happens specifically right after this instantiation.
    if (getBool("startup", "devatstart") || getBool("startup", "confsatstart"))
        QTimer::singleShot(500, this, &IndiModule::OnStartupConnectDevices);
}

void IndiModule::OnStartupConnectDevices()
{
    if (!getBool("startup", "devatstart")) return;
    connectAllDevices();
    if (getBool("startup", "confsatstart")) loadDevicesConfs();
}

/*!
 * Connects to indi server
 * Should we add host/port ??
 * IMHO this would be overkill as headless instance of OST and indiserver should be 99% hosted on the same machine
 * It would be easy to manage 1% remaining with indiserver chaining capabilities
 */
bool IndiModule::connectIndi()
{
    // A connect request - from any source - always cancels a previous
    // deliberate disconnect, otherwise connectIndiTimer() would never be
    // allowed to take over again afterwards.
    mIndiManualDisconnect = false;

    if (isServerConnected())
    {
        //sendWarning("Indi server already connected");
        newUniversalMessage("Indi server already connected");
    }
    else
    {
        // Explicit, rather than trusting that whatever got us to
        // isServerConnected()==false already cleared everything a clean
        // disconnectServer() call promises to (issue #273: ghost devices
        // surviving an indiserver kill+restart) - every reconnect starts
        // from a known-clean slate. A no-op if already fully torn down.
        disconnectServer();
        setServer(getString("server", "host").toStdString().c_str(), getInt("server", "port"));
        if (connectServer())
        {
            newUniversalMessage("Indi server connected");
            logInfo("Indi server connected");
            mIndiConnectFailureLogged = false;
            QTimer::singleShot(500, this, &IndiModule::OnAfterIndiConnectIndiTimer);
        }
        else if (!mIndiConnectFailureLogged)
        {
            logError("%1 - Couldn't connect to Indi server", {QString("connectIndi")});
            mIndiConnectFailureLogged = true;
        }
    }
    updateServerActionSwitches();
    return isServerConnected();
}
bool IndiModule::disconnectIndi(void)
{
    if (!isServerConnected())
    {
        logWarning("%1 - Indi server already disconnected", {QString("disconnectIndi")});
    }
    else if (!disconnectServer())
    {
        logError("%1 - Couldn't disconnect from Indi server", {QString("disconnectIndi")});
    }
    else
    {
        logInfo("%1 - Indi server disconnected", {QString("disconnectIndi")});
        mIndiManualDisconnect = true;
    }
    updateServerActionSwitches();
    return !isServerConnected();
}
void IndiModule::updateServerActionSwitches()
{
    bool connected = isServerConnected();
    getEltBool("serveractions", "conserv")->setValue(connected, false);
    getEltBool("serveractions", "disconserv")->setValue(!connected, true);
}
/*!
 * Asks every device to connect
 */
bool IndiModule::connectAllDevices()
{
    int err = 0;
    for (INDI::BaseDevice dp : getDevices())
    {
        // getDevices() keeps an invalidated entry (empty name) per device
        // ever seen, even well after it genuinely disappears - see
        // OnAfterIndiConnectIndiTimer()'s own comment.
        if (!dp.isValid())
            continue;
        QString name = QString(dp.getDeviceName());
        if (!connectDevice(name))
        {
            err++;
            continue;
        }
        if (dp.getDriverInterface() & INDI::BaseDevice::CCD_INTERFACE)
        {
            logDebug("Set blob mode %1", {name});
            setBLOBMode(B_ALSO, dp.getDeviceName(), nullptr);
        }
    }
    return err == 0;
}
/*!
 * Asks every device to disconnect
 */
bool IndiModule::disconnectAllDevices()
{
    int err = 0;
    for (INDI::BaseDevice dp : getDevices())
    {
        if (!dp.isValid())
            continue;
        if (!disconnectDevice(QString(dp.getDeviceName())))
            err++;
    }
    return err == 0;
}
bool IndiModule::connectDevice(QString deviceName)
{
    if (!isServerConnected())
    {
        logWarning("%1 - Indi server is not connected", {QString("connectDevice")});
        return false;
    }
    INDI::BaseDevice dev = getDevice(deviceName.toStdString().c_str());
    if (!dev.isValid())
    {
        logError("%1 - Unable to find %2 device", {QString("connectDevice"), deviceName});
        return false;
    }

    INDI::PropertySwitch svp = dev.getSwitch("CONNECTION");

    if (!svp.isValid())
    {
        logError("%1 - Couldn't find CONNECTION switch for %2", {QString("connectDevice"), deviceName});
        return false;
    }
    for (std::size_t  j = 0; j < svp.size(); j++)
    {
        if (strcmp(svp[j].name, "CONNECT") == 0)
        {
            svp[j].setState(ISS_ON);
        }
        else
        {
            svp[j].setState(ISS_OFF);
        }
    }
    sendNewSwitch(svp);
    return true;
}
bool IndiModule::disconnectDevice(QString deviceName)
{
    if (!isServerConnected())
    {
        logWarning("%1 - Indi server is not connected", {QString("disconnectDevice")});
        return false;
    }
    INDI::BaseDevice dev = getDevice(deviceName.toStdString().c_str());
    if (!dev.isValid())
    {
        logError("%1 - Unable to find %2 device", {QString("disconnectDevice"), deviceName});
        return false;
    }

    INDI::PropertySwitch svp = dev.getSwitch("CONNECTION");

    if (!svp.isValid())
    {
        logError("%1 - Couldn't find CONNECTION switch for %2", {QString("disconnectDevice"), deviceName});
        return false;
    }
    for (std::size_t j = 0; j < svp.size(); j++)
    {
        if (strcmp(svp[j].name, "DISCONNECT") == 0)
        {
            svp[j].setState(ISS_ON);
        }
        else
        {
            svp[j].setState(ISS_OFF);
        }
    }
    sendNewSwitch(svp);
    return true;

}
/*!
 * Asks every device to load saved configuration
 */
bool IndiModule::loadDevicesConfs()
{
    int err = 0;
    std::vector<INDI::BaseDevice> devs = getDevices();
    for(std::size_t i = 0; i < devs.size(); i++)
    {
        if (!devs[i].isValid())
            continue;
        logInfo("%1 - Loading device conf for %2", {QString("loadDevicesConfs"), QString(devs[i].getDeviceName())});
        if (devs[i].isConnected())
        {
            INDI::PropertySwitch svp = devs[i].getSwitch("CONFIG_PROCESS");

            if (!svp.isValid())
            {
                logError("%1 - Couldn't find CONFIG_PROCESS switch for %2", {QString("loadDevicesConfs"), QString(devs[i].getDeviceName())});
                err++;
            }
            else
            {
                for (std::size_t j = 0; j < svp.size(); j++)
                {
                    if (strcmp(svp[j].name, "CONFIG_LOAD") == 0)
                    {
                        svp[j].setState(ISS_ON);
                    }
                    else
                    {
                        svp[j].setState(ISS_OFF);
                    }
                }
                sendNewSwitch(svp);
            }

        }
    }
    if (err == 0) return true;
    else return false;

}
auto IndiModule::sendModNewNumber(const QString &deviceName, const QString &propertyName, const QString  &elementName,
                                  const double &value) -> bool
{
    //qDebug() << "sendModNewNumber" << " " << deviceName << "-" << propertyName << "-" << elementName << "-" << value;
    if (!isServerConnected())
    {
        logError("Indi server is not connected");
        return false;
    }

    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());

    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("sendModNewNumber"), deviceName});
        return false;
    }
    INDI::PropertyNumber prop = dp.getNumber(propertyName.toStdString().c_str());
    if (!prop.isValid())
    {
        logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("sendModNewNumber"), deviceName, propertyName});
        return false;
    }

    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, elementName.toStdString().c_str()) == 0)
        {
            prop.findWidgetByName(elementName.toStdString().c_str())->value = value;
            sendNewNumber(prop);
            return true;
        }
    }
    logError("%1 - Unable to find %2/%3/%4 element. Aborting.", {QString("sendModNewNumber"), deviceName, propertyName, elementName});
    return false;

}
bool IndiModule::requestCapture(const QString &deviceName, const double &exposure, const double &gain, const double &offset)
{
    double wgain = gain;
    double woffset = offset;
    double wexpose = exposure;

    // Issue #276 - armed before any of the checks below, not just once
    // the exposure actually gets sent: a device/connect failure further
    // down used to only get whatever one-off logError/logWarning that
    // specific path printed, and some callers (e.g. Sequencer::
    // SMEvalShot()) don't even look at this function's return value -
    // left stuck "Exposing" forever on a failure that never flagged
    // anything. Now every failure path homogeneously ends up logged and
    // flagged as error once the timeout fires, regardless of module or
    // of which check actually failed.
    if (mIsImager)
    {
        mCaptureDeviceName = deviceName;
        mCaptureExposureSeconds = wexpose;
        // Issue #294 - requestCapture() can itself be reached from an
        // INDI thread (e.g. Navigator::doCapture(), called from its own
        // onUpdateProperty()), same as the matching ->stop() call in
        // updateProperty() already had to be marshalled for exactly this
        // reason (QObject::killTimer/startTimer: not callable from
        // another thread) - mCaptureTimeoutTimer->start() needs the same
        // treatment, and the two elements below are shared model objects.
        invokeOnMainThread([this, wexpose]()
        {
            getEltPrg("captureprogress", "exposureprogress")->setPrgValue(0.0, false);
            getEltPrg("captureprogress", "exposureprogress")->setDynLabel("Preparing", true);
            // +5s: margin over the exposure itself, not a guess at
            // transfer time on top of it - a real BLOB transfer is
            // seconds at most even on a slow link, nowhere near worth
            // padding further.
            mCaptureTimeoutTimer->start(qRound((wexpose + 5.0) * 1000.0));
        });
    }

    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());
    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("requestCapture"), deviceName});
        abortCapture("Device not found");
        return false;
    }
    if (dp == false)
    {
        logWarning("%1 - %2 not connected, trying to connect", {QString("requestCapture"), deviceName});
        if (!connectDevice(deviceName))
        {
            abortCapture("Device not connected");
            return false;
        }
    }
    setBLOBMode(B_ALSO, deviceName.toStdString().c_str(), nullptr);
    setCaptureFormat(deviceName);
    // Each driver stores gain and offset in a different property:
    //   ZWO/PlayerOne/SVBony: CCD_CONTROLS/Gain and CCD_CONTROLS/Offset
    //   QHY:                  CCD_GAIN/GAIN and CCD_OFFSET/OFFSET
    //   Touptek:              CCD_CONTROLS/Gain and CCD_OFFSET/OFFSET
    // Find them by element name or label, with the same rule as
    // isCameraControlProperty(). Set each one on the first writable
    // number property that contains it. Send each changed property once.
    bool gainDone = false;
    bool offsetDone = false;
    auto clamp = [this, &deviceName](const char *what, double wanted, double min, double max)
    {
        if (wanted < min)
        {
            logWarning("%1 - %2 %3 requested too low (%4), setting to %5", {QString("requestCapture"), deviceName, QString(what), wanted, min});
            return min;
        }
        if (wanted > max)
        {
            logWarning("%1 - %2 %3 requested too high (%4), setting to %5", {QString("requestCapture"), deviceName, QString(what), wanted, max});
            return max;
        }
        return wanted;
    };
    for (const auto &p : dp.getProperties())
    {
        if (gainDone && offsetDone) break;
        if (p.getType() != INDI_NUMBER || p.getPermission() == IP_RO) continue;
        INDI::PropertyNumber prop = p;
        if (!prop.isValid()) continue;
        bool changed = false;
        for (std::size_t i = 0; i < prop.size(); i++)
        {
            if (!gainDone && isCameraNumberElement(prop[i].getName(), prop[i].getLabel(), "gain"))
            {
                wgain = clamp("gain", wgain, prop[i].getMin(), prop[i].getMax());
                prop[i].setValue(wgain);
                gainDone = changed = true;
            }
            else if (!offsetDone && isCameraNumberElement(prop[i].getName(), prop[i].getLabel(), "offset"))
            {
                woffset = clamp("offset", woffset, prop[i].getMin(), prop[i].getMax());
                prop[i].setValue(woffset);
                offsetDone = changed = true;
            }
        }
        if (changed) sendNewNumber(prop);
    }

    if (!sendModNewNumber(deviceName, "CCD_EXPOSURE", "CCD_EXPOSURE_VALUE", wexpose))
    {
        abortCapture("Exposure request failed");
        return false;
    }

    if (mIsImager)
        getEltPrg("captureprogress", "exposureprogress")->setDynLabel(
            "Exposing " + formatCaptureDuration(0) + " / " + formatCaptureDuration(wexpose), true);

    emit requestCaptureDone();
    return true;


}
// Best-effort 8/16-bit capture-format selection from the module's own
// "parms/bitdepth" element.
//
// There is no universal INDI property for pixel bit depth. CCD_CAPTURE_FORMAT
// (libindi >= 1.9.7) is the closest: most CMOS drivers expose it with
// INDI_RAW8 / INDI_RAW16 widgets, but it is absent on others -- the CCD
// Simulator and most DSLR drivers -- which then simply capture at their
// native depth. A missing property, or no INDI_RAW8/16 widget, is logged as
// info and is not treated as an error.
bool IndiModule::setCaptureFormat(const QString &deviceName)
{
    if (!getStore().contains("parms") || !getStore()["parms"]->getElts()->contains("bitdepth"))
        return false;

    long const bits = getInt("parms", "bitdepth");
    if (bits != 8 && bits != 16)
        return false;

    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());
    if (!dp.isValid())
        return false;

    INDI::PropertySwitch prop = dp.getSwitch("CCD_CAPTURE_FORMAT");
    if (!prop.isValid())
    {
        //logInfo("setCaptureFormat - %1 has no CCD_CAPTURE_FORMAT, keeping native depth", {deviceName});
        return false;
    }

    const char *want = (bits == 16) ? "INDI_RAW16" : "INDI_RAW8";
    bool found = false;
    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, want) == 0)
        {
            found = true;
            break;
        }
    }
    if (!found)
    {
        //logInfo("setCaptureFormat - %1 has no %2 capture format, keeping current", {deviceName, QString(want)});
        return false;
    }

    return sendModNewSwitch(deviceName, "CCD_CAPTURE_FORMAT", QString(want), ISS_ON);
}
bool IndiModule::getModNumber(const QString &deviceName, const QString &propertyName, const QString  &elementName,
                              double &value)
{
    //qDebug() << "getModNumber" << " " << deviceName << " " << propertyName<< " " << elementName;
    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());

    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("getModNumber"), deviceName});
        return false;
    }
    INDI::PropertyNumber prop = dp.getNumber(propertyName.toStdString().c_str());
    if (!prop.isValid())
    {
        logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("getModNumber"), deviceName, propertyName});
        return false;
    }

    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, elementName.toStdString().c_str()) == 0)
        {
            value = prop.findWidgetByName(elementName.toStdString().c_str())->getValue();
            return true;
        }
    }
    logError("%1 - Unable to find %2/%3/%4 element. Aborting.", {QString("getModNumber"), deviceName, propertyName, elementName});

    return false;
}
bool IndiModule::getModSwitch(const QString &deviceName, const QString &propertyName, const QString  &elementName,
                              bool &value)
{
    //qDebug() << "getModswitch " << "-" << deviceName << "-" << propertyName<< "-" << elementName;
    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());

    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("getModSwitch"), deviceName});
        return false;
    }
    INDI::PropertySwitch prop = dp.getSwitch(propertyName.toStdString().c_str());
    if (!prop.isValid())
    {
        logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("getModSwitch"), deviceName, propertyName});
        return false;
    }

    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, elementName.toStdString().c_str()) == 0)
        {
            value = prop.findWidgetByName(elementName.toStdString().c_str())->getState();
            return true;
        }
    }
    logError("%1 - Unable to find %2/%3/%4 element. Aborting.", {QString("getModSwitch"), deviceName, propertyName, elementName});
    return false;
}
bool IndiModule::getModText(const QString &deviceName, const QString &propertyName, const QString  &elementName,
                            QString &value)
{
    //qDebug() << "getModText" << "-" << deviceName << "-" << propertyName<< "-" << elementName;
    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());

    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("getModText"), deviceName});
        return false;
    }
    INDI::PropertyText prop = dp.getText(propertyName.toStdString().c_str());
    if (!prop.isValid())
    {
        logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("getModText"), deviceName, propertyName});
        return false;
    }

    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, elementName.toStdString().c_str()) == 0)
        {
            value = prop.findWidgetByName(elementName.toStdString().c_str())->getText();
            return true;
        }
    }
    logError("%1 - Unable to find %2/%3/%4 element. Aborting.", {QString("getModText"), deviceName, propertyName, elementName});
    return false;
}
bool IndiModule::sendModNewText  (QString deviceName, QString propertyName, QString elementName, QString text)
{
    //qDebug() << "sendModNewText" << "-" << deviceName << "-" << propertyName<< "-" << elementName;
    if (!isServerConnected())
    {
        logError("Indi server is not connected");
        return false;
    }

    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());

    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("sendModNewText"), deviceName});
        return false;
    }
    INDI::PropertyText prop = dp.getText(propertyName.toStdString().c_str());
    if (!prop.isValid())
    {
        logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("sendModNewText"), deviceName, propertyName});
        return false;
    }

    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, elementName.toStdString().c_str()) == 0)
        {
            prop.findWidgetByName(elementName.toStdString().c_str())->setText(text.toStdString());
            sendNewText(prop);
            return true;
        }
    }
    logError("%1 - Unable to find %2/%3/%4 element. Aborting.", {QString("sendModNewText"), deviceName, propertyName, elementName});
    return false;
}
bool IndiModule::sendModNewSwitch(QString deviceName, QString propertyName, QString elementName, ISState sw)
{
    //qDebug() << "sendModNewswitch " << "-" << deviceName << "-" << propertyName<< "-" << elementName;
    if (!isServerConnected())
    {
        logError("Indi server is not connected");
        return false;
    }

    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());

    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("sendModNewSwitch"), deviceName});
        return false;
    }
    INDI::PropertySwitch prop = dp.getSwitch(propertyName.toStdString().c_str());
    if (!prop.isValid())
    {
        logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("sendModNewSwitch"), deviceName, propertyName});
        return false;
    }
    //logDebug("%1 - %2/%3/%4 - %5", {QString("sendModNewSwitch"), deviceName, propertyName, elementName, sw});
    if (prop.getRule() == ISR_1OFMANY)
    {
        //logDebug("ISR_1OFMANY");
        for (std::size_t i = 0; i < prop.size(); i++) prop[i].s = ISS_OFF;
    }
    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, elementName.toStdString().c_str()) == 0)
        {
            prop[i].setState(sw);
            sendNewSwitch(prop);
            return true;
        }
    }
    logError("%1 - Unable to find %2/%3/%4 element. Aborting.", {QString("sendModNewSwitch"), deviceName, propertyName, elementName});
    return false;

}
bool IndiModule::frameSet(QString devicename, double x, double y, double width, double height)
{
    //qDebug() << "frameSet" << "-" << devicename;
    INDI::BaseDevice dp = getDevice(devicename.toStdString().c_str());
    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("frameSet"), devicename});
        return false;
    }

    INDI::PropertyNumber prop = dp.getNumber("CCD_FRAME");
    if (!prop.isValid())
    {
        logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("frameSet"), devicename, QString("CCD_FRAME")});
        return false;
    }

    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, "X") == 0)
        {
            prop[i].value = x;
        }
        if (strcmp(prop[i].name, "Y") == 0)
        {
            prop[i].value = y;
        }
        if (strcmp(prop[i].name, "WIDTH") == 0)
        {
            prop[i].value = width;
        }
        if (strcmp(prop[i].name, "HEIGHT") == 0)
        {
            prop[i].value = height;
        }
    }

    sendNewNumber(prop);
    return true;
}
bool IndiModule::frameReset(QString devicename)
{
    //qDebug() << "frameReset" << "-" << devicename;
    INDI::BaseDevice dp = getDevice(devicename.toStdString().c_str());
    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("frameReset"), devicename});
        return false;
    }

    INDI::PropertySwitch prop = dp.getSwitch("CCD_FRAME_RESET");
    if (!prop.isValid())
    {
        logError("%1 - Unable to find %2/%3 property. Aborting.", {QString("frameReset"), devicename, QString("CCD_FRAME_RESET")});
        return false;
    }

    for (std::size_t i = 0; i < prop.size(); i++)
    {
        if (strcmp(prop[i].name, "RESET") == 0)
        {
            prop[i].s = ISS_ON;
        }
    }

    sendNewSwitch(prop);
    emit askedFrameReset(devicename);
    return true;
}
bool IndiModule::createDeviceProperty(const QString &key, const QString &label, const QString &level1,
                                      const QString &level2, const QString &order, INDI::BaseDevice::DRIVER_INTERFACE interface)
{
    std::vector<INDI::BaseDevice> devs = getDevices();
    OST::PropertyMulti* pm = new OST::PropertyMulti(key, label, OST::ReadWrite, level1, level2, order, true, false);
    OST::ElementString* s = new  OST::ElementString("name", "name", "", "");
    s->setValue("--", false);
    s->setAutoUpdate(true);
    pm->addElt(s);

    for(std::size_t i = 0; i < devs.size(); i++)
    {
        if (devs[i].getDriverInterface() & interface)
        {
            s->lovAdd(devs[i].getDeviceName(), devs[i].getDeviceName());
        }
    }
    createProperty(pm);
    return true;
}
void IndiModule::OnAfterIndiConnectIndiTimer()
{
    std::vector<INDI::BaseDevice> devs = getDevices();
    for(std::size_t i = 0; i < devs.size(); i++)
    {
        // getDevices() keeps one entry per device name ever seen on this
        // connection for its whole lifetime - a disconnect (clearDevices(),
        // called by both the crash-recovery path and a plain reconnect)
        // invalidates each entry in place rather than removing it, so a
        // name that doesn't currently have a real device behind it still
        // shows up here, with an empty getDeviceName(). Confirmed live:
        // every reconnect logged one spurious "Unable to find device" per
        // previously known device, until the server resends its defDevice
        // for each (which revalidates the matching entry here).
        if (!devs[i].isValid())
            continue;
        QString d = devs[i].getDeviceName();
        if (!devs[i].isConnected())
        {
            connectDevice(d);
        }
    }
    refreshDeviceslovs();
}
bool IndiModule::refreshDeviceslovs()
{
    // Issue #294 - called from both the INDI client thread (newDevice/
    // removeDevice/serverDisconnected/updateProperty) and the main thread
    // (onExternalEvent, OnAfterIndiConnectIndiTimer): the LovString
    // objects below are created once in this module's own constructor
    // (main-thread affinity already correct), but lovClear()/lovAdd() are
    // plain writes with no synchronization against the main thread's own
    // JSON serialization. Deferring unconditionally, even when already
    // called from the main thread, keeps this one function safe from
    // either caller without duplicating it.
    invokeOnMainThread([this]()
    {
        getGlovString("DRIVER_INTERFACE-GENERAL_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-CCD_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-TELESCOPE_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-GUIDER_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-FOCUSER_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-FILTER_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-GPS_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-WEATHER_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-DOME_INTERFACE")->lovClear();
        getGlovString("DRIVER_INTERFACE-AUX_INTERFACE")->lovClear();

        // Not connected at all right now - nothing can be meaningfully
        // "connected" regardless of whatever getDevices() still caches
        // from before a server-side disconnect (issue #273,
        // serverDisconnected() above relies on this to actually clear
        // the slate).
        if (!isServerConnected())
            return;

        std::vector<INDI::BaseDevice> devs = getDevices();
        for(std::size_t i = 0; i < devs.size(); i++)
        {
            QString d = devs[i].getDeviceName();
            if (devs[i].isConnected())
            {
                getGlovString("DRIVER_INTERFACE-GENERAL_INTERFACE")->lovAdd(d, d);

                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::CCD_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-CCD_INTERFACE")->lovAdd(d, d);
                }
                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::TELESCOPE_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-TELESCOPE_INTERFACE")->lovAdd(d, d);
                }
                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::GUIDER_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-GUIDER_INTERFACE")->lovAdd(d, d);
                }
                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::FOCUSER_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-FOCUSER_INTERFACE")->lovAdd(d, d);
                }
                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::FILTER_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-FILTER_INTERFACE")->lovAdd(d, d);
                }
                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::GPS_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-GPS_INTERFACE")->lovAdd(d, d);
                }
                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::WEATHER_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-WEATHER_INTERFACE")->lovAdd(d, d);
                }
                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::DOME_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-DOME_INTERFACE")->lovAdd(d, d);
                }
                if (devs[i].getDriverInterface() & INDI::BaseDevice::DRIVER_INTERFACE::AUX_INTERFACE)
                {
                    getGlovString("DRIVER_INTERFACE-AUX_INTERFACE")->lovAdd(d, d);
                }
            }
        }
    });
    return true;
}
bool IndiModule::defineMeAsFocuser()
{
    // "focus" family: only one focuser type exists today, but Sequencer's
    // slaves.focusmodule (and Monitor's e.focus) already target
    // "family-focus" rather than "loadedModules-focus" - see sequencer.json/
    // monitor.json - so any future alternative focuser is pickable the
    // same way "blindpec" already is for "guiding", with no client-side
    // change needed.
    declareFamily("focus");
    giveMeAParms("exposure");
    giveMeAState();
    defineMeAsImager();
    giveMeAnActions();

    OST::PropertyMulti* pm = getProperty("actions");
    pm->setRule(OST::SwitchsRule::AtMostOne);
    OST::ElementBool* b = new  OST::ElementBool("abortfocus", "Abort focus", "foc99", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("stop");
    pm->addElt(b);
    b = new  OST::ElementBool("autofocus", "Autofocus", "foc50", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("play_arrow");
    pm->addElt(b);
    b = new  OST::ElementBool("loop", "Loop", "foc70", "");
    b->setDirectEdit(true);
    b->setValue(false, false);
    b->setPreIcon("forward_media");
    pm->addElt(b);
    mIsFocuser = true;
    return true;

}
bool IndiModule::defineMeAsGuider()
{
    // "guiding" family: lets any module declaring it (Guider, BlindPEC, ...)
    // be picked as a generic guiding slave (e.g. Sequencer.slaves.guidermodule,
    // listOfValues "family-guiding") regardless of its actual type/class -
    // see Basemodule::declareFamily()'s doc comment.
    declareFamily("guiding");
    giveMeAParms("exposure");
    giveMeAState();
    defineMeAsImager();
    giveMeAnActions();

    OST::PropertyMulti* pm = getProperty("actions");
    pm->setRule(OST::SwitchsRule::AtMostOne);
    OST::ElementBool* b = new  OST::ElementBool("abortguider", "Abort guider", "guid99", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    pm->addElt(b);
    b->setPreIcon("stop");
    b = new  OST::ElementBool("guide", "Guide", "guid50", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("play_arrow");
    pm->addElt(b);
    b = new  OST::ElementBool("calibrate", "Calibrate", "guid00", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("arrows_output");
    pm->addElt(b);
    b = new  OST::ElementBool("resetcalibration", "Reset calibration", "guid10", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("block");
    pm->addElt(b);
    b = new  OST::ElementBool("dither", "Dither", "guid11", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("shuffle");
    pm->addElt(b);
    b = new  OST::ElementBool("analyse", "Analyse", "guid60", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("query_stats");
    pm->addElt(b);
    mIsGuider = true;
    return true;

}
bool IndiModule::defineMeAsSequencer()
{
    giveMeAParms("exposure");
    giveMeAState();
    defineMeAsImager();
    giveMeAnActions();

    OST::PropertyMulti* pm = getProperty("actions");
    pm->setRule(OST::SwitchsRule::AtMostOne);
    OST::ElementBool* b = new  OST::ElementBool("abortsequence", "Abort sequence", "seq99", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("stop");
    pm->addElt(b);
    b = new  OST::ElementBool("startsequence", "Start sequence", "seq00", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    pm->addElt(b);
    b->setPreIcon("play_arrow");
    mIsSequencer = true;
    return true;
}
bool IndiModule::defineMeAsPlanner()
{
    // Single implementation today (Planner), no family declared for that
    // reason - added purely so its start/stop actions live in one place
    // like every other slave-facing module's, per Gilles's 2026-09-26
    // audit ("il faut verifier tous les modules qui ont des esclaves ...
    // ces commandes doivent etre definies dans les DefineMeAsXXX").
    giveMeAnActions();
    giveMeALocation();
    // Issue #237 - every other defineMeAsXXX() (Focuser/Guider/Sequencer/
    // Navigator) gives its module a "signals"/state property; this one
    // never did, so Planner had no state capability at all.
    giveMeAState();

    OST::PropertyMulti* pm = getProperty("actions");
    pm->setRule(OST::SwitchsRule::AtMostOne);
    OST::ElementBool* b = new  OST::ElementBool("start", "Start", "010", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    pm->addElt(b);
    b = new  OST::ElementBool("stop", "Stop", "020", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    pm->addElt(b);
    mIsPlanner = true;
    return true;

}
QSharedPointer<fileio> IndiModule::currentImage()
{
    QMutexLocker locker(&mImageMutex);
    return _image;
}

void IndiModule::onStretchModeChanged()
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;
    img->setStretchMode(stretchModeFromInt(getInt("imgparms", "stretch")));
    img->generateQImage();
    refreshPreview();
}

bool IndiModule::loadImageFromBlob(INDI::PropertyBlob pblob, int histoSize, const std::function<void()> &afterLoad)
{
    // _image is reassigned to a brand new object (never mutated in
    // place), so afterLoad() below can only ever race against a
    // concurrent onStretchModeChanged() touching this same new object -
    // held off by keeping mImageMutex for the whole call, same as
    // before. It does NOT protect against the separate, longer-lived
    // async race (StellarSolver's own successSEP callback, well after
    // this function has returned) - that one is why _image is a
    // QSharedPointer and why analysis code spanning that gap must use
    // currentImage()'s own snapshot instead of _image.
    QMutexLocker locker(&mImageMutex);
    _image = QSharedPointer<fileio>::create();
    _image->setStretchMode(stretchModeFromInt(getInt("imgparms", "stretch")));
    bool ok = _image->loadBlob(pblob, histoSize);
    // A malformed/truncated BLOB fails loadBlob() before CalcStats() ever
    // runs - afterLoad() used to fire anyway, treating a half-loaded
    // _image (sane dimensions, empty histogram) as a real new frame and
    // handing it straight to the analysis pipeline.
    if (ok && afterLoad)
        afterLoad();
    return ok;
}

bool IndiModule::loadImageFromFits(const QString &path, const std::function<void()> &afterLoad)
{
    QMutexLocker locker(&mImageMutex);
    _image = QSharedPointer<fileio>::create();
    _image->setStretchMode(stretchModeFromInt(getInt("imgparms", "stretch")));
    bool ok = _image->loadFits(path);
    if (ok)
        _image->generateQImage();
    if (ok && afterLoad)
        afterLoad();
    return ok;
}

using namespace SolverHostProtocol;

SolverHostClient *IndiModule::solverClient()
{
    if (!mSolverClient)
        mSolverClient = new SolverHostClient(getWebroot(), getModuleName(), this);
    return mSolverClient;
}

bool IndiModule::findStars(const std::function<Parameters()> &buildParams, int zones)
{
    // Can be reached from a thread other than this module's own (e.g. a
    // BLOB arriving while a loop measures frames one after another, or a
    // state machine step off an INDI property update) - solverClient()'s
    // own send() bounces itself cross-thread, but mAnalysisImage/currentImage()
    // below are this module's own model state, so the whole body is
    // bounced in one go rather than just the IPC call, since callers
    // (polar.cpp/sequencer.cpp) need the real return value back
    // synchronously too.
    if (QThread::currentThread() != thread())
    {
        bool result = false;
        QMetaObject::invokeMethod(this, [this, &buildParams, zones, &result]() { result = findStars(buildParams, zones); },
                                   Qt::BlockingQueuedConnection);
        return result;
    }

    mAnalysisImage = currentImage();
    if (!mAnalysisImage)
        return false;

    SolverHostClient *client = solverClient();
    FITSImage::Statistic stats = mAnalysisImage->getStats();
    QString shmPath = client->writeAnalysisBuffer(mAnalysisImage->getImageBuffer(), pixelBufferSize(stats));

    QJsonObject req;
    req["cmd"] = "findstars";
    req["imagePath"] = shmPath;
    req["stats"] = statisticToJson(stats);
    req["zones"] = zones;
    req["params"] = parametersToJson(buildParams());

    client->send(req, [this](const QJsonObject &resp)
    {
        if (resp["ok"].toBool())
        {
            _solver.stars.clear();
            for (const auto &v : resp["stars"].toArray())
                _solver.stars.append(starFromJson(v.toObject()));
            _solver.HFRavg = resp["hfrAvg"].toDouble();
            _solver.HFRavgDev = resp["hfrAvgDev"].toDouble();
            _solver.HFRZones = resp["hfrZones"].toInt(1);
            _solver.HFRavgZone = floatListFromJson(resp["hfrAvgZone"].toArray());
            _solver.HFRavgDevZone = floatListFromJson(resp["hfrAvgDevZone"].toArray());
            _solver.thetaAvgZone = floatListFromJson(resp["thetaAvgZone"].toArray());
            _solver.thetaDevAvgZone = floatListFromJson(resp["thetaDevAvgZone"].toArray());
            _solver.aAxeAvgZone = floatListFromJson(resp["aAxeAvgZone"].toArray());
            _solver.bAxeAvgZone = floatListFromJson(resp["bAxeAvgZone"].toArray());
            _solver.eAxeAvgZone = floatListFromJson(resp["eAxeAvgZone"].toArray());
        }
        else
        {
            // Clear rather than leave the previous call's results in
            // place - a stars.size()-based guard in a starsFound()
            // handler must see an empty frame, not stale data from
            // whatever frame last succeeded. Covers the zone arrays too
            // (HFRZones back to its no-zone default) - a handler that
            // only checked stars.size() used to still redraw the last
            // successful call's deformation map over a failed frame.
            _solver.stars.clear();
            _solver.HFRavg = 0;
            _solver.HFRavgDev = 0;
            _solver.HFRZones = 1;
            _solver.HFRavgZone.clear();
            _solver.HFRavgDevZone.clear();
            _solver.thetaAvgZone.clear();
            _solver.thetaDevAvgZone.clear();
            _solver.aAxeAvgZone.clear();
            _solver.bAxeAvgZone.clear();
            _solver.eAxeAvgZone.clear();
            logDebug("solver request failed: %1", {resp["error"].toString()});
        }
        // starsFound() is always emitted, same contract as before - a
        // lower-level failure (image load, timeout, crash) still looks
        // like "no stars" to a handler that only checks stars.size().
        // starsFindFailed() additionally fires just for a real failure,
        // for a handler that needs to react differently to it.
        emit starsFound();
        if (!resp["ok"].toBool())
            emit starsFindFailed();
        // Kill the child right after this one job - the whole point of
        // running it out-of-process (issue #277) is that nothing stays
        // resident between uses; leaving it alive "for reuse" would also
        // mean a later rebuilt binary never takes effect until something
        // happens to release it some other way (confirmed live: a
        // rebuilt ostsolverhost kept being ignored by an already-running
        // child that a prior call had left alive).
        releaseSolver();
    });
    return true;
}

bool IndiModule::solveField(const std::function<SolveFieldRequest()> &buildRequest)
{
    // See findStars()'s own comment - same cross-thread reasoning,
    // same whole-body bounce.
    if (QThread::currentThread() != thread())
    {
        bool result = false;
        QMetaObject::invokeMethod(this, [this, &buildRequest, &result]() { result = solveField(buildRequest); },
                                   Qt::BlockingQueuedConnection);
        return result;
    }

    mAnalysisImage = currentImage();
    if (!mAnalysisImage)
        return false;

    SolverHostClient *client = solverClient();
    FITSImage::Statistic stats = mAnalysisImage->getStats();
    QString shmPath = client->writeAnalysisBuffer(mAnalysisImage->getImageBuffer(), pixelBufferSize(stats));

    SolveFieldRequest sreq = buildRequest();

    QJsonObject req;
    req["cmd"] = "solvefield";
    req["imagePath"] = shmPath;
    req["stats"] = statisticToJson(stats);
    req["params"] = parametersToJson(sreq.params);
    if (!sreq.indexFolders.isEmpty())
    {
        QJsonArray arr;
        for (const auto &folder : sreq.indexFolders)
            arr.append(folder);
        req["indexFolders"] = arr;
    }
    if (sreq.useScale)
    {
        req["useScale"] = true;
        req["scaleLow"] = sreq.scaleLow;
        req["scaleHigh"] = sreq.scaleHigh;
    }
    if (sreq.usePosition)
    {
        req["searchRaDeg"] = sreq.searchRaDeg;
        req["searchDecDeg"] = sreq.searchDecDeg;
    }

    client->send(req, [this](const QJsonObject &resp)
    {
        if (resp["ok"].toBool())
        {
            _solver.solution = solutionFromJson(resp["solution"].toObject());
            emit fieldSolved();
        }
        else
        {
            emit fieldSolveFailed();
        }
        // See findStars()'s own comment - kill right after this one job,
        // never left alive "for reuse".
        releaseSolver();
    });
    return true;
}

void IndiModule::releaseSolver()
{
    if (mSolverClient)
        mSolverClient->release();
}

bool IndiModule::giveMeAnImage()
{
    // "image" is the live frame itself - read-only, no profile (it's
    // ephemeral data, nothing to restore). "imgparms" is how it's
    // rendered for preview (stretch/jpeg quality) - real settings, so
    // read-write with profile. Both kept separate from "parms", which
    // is the capture/shot side (exposure/gain/offset/bitdepth). Stacker
    // uses this directly without going through defineMeAsImager(), since
    // it displays a live preview but has its own capture pipeline.
    if (!getStore().contains("image"))
    {
        OST::PropertyMulti* dynprop = new OST::PropertyMulti("image", "Image", OST::ReadOnly, "Control",
                "", "000Control222", false, false);
        createProperty(dynprop);
    }

    OST::PropertyMulti * pmImage = getProperty("image");

    if (!pmImage->getElts()->contains("image"))
    {
        OST::ElementImg* img = new OST::ElementImg("image", "", "00", "");
        pmImage->addElt(img);
    }

    // Issue #276: shared exposure progress, generic across every imager
    // module instead of each one hand-rolling its own (Sequencer still
    // keeps its own sequence-wide one on top of this, see newExp()). Its
    // own property, not an element on "image" - that one also carries
    // the actual jpeg, and the frontend reloads the image on every
    // update to the property it belongs to, so a per-frame progress tick
    // was making the preview flicker on every update.
    if (!getStore().contains("captureprogress"))
    {
        OST::PropertyMulti* dynprop = new OST::PropertyMulti("captureprogress", "Capture progress", OST::ReadOnly,
                "Control", "", "000Control2225", false, false);
        createProperty(dynprop);
    }

    OST::PropertyMulti * pmCaptureProgress = getProperty("captureprogress");

    if (!pmCaptureProgress->getElts()->contains("exposureprogress"))
    {
        OST::ElementPrg* p = new OST::ElementPrg("exposureprogress", "Exp.", "01", "");
        p->setPrgType(OST::bar);
        p->setPrgValue(0.0, false);
        p->setDynLabel("Idle", false);
        pmCaptureProgress->addElt(p);
    }

    if (!getStore().contains("imgparms"))
    {
        OST::PropertyMulti* dynprop = new OST::PropertyMulti("imgparms", "Image parameters", OST::ReadWrite,
                "exposure", "", "000Control223", true, false);
        createProperty(dynprop);
    }

    OST::PropertyMulti * pmParms = getProperty("imgparms");

    if (!pmParms->getElts()->contains("stretch"))
    {
        // Preview-only - the canonical FITS/stack buffer this module
        // reads/writes is never touched, only the generated preview
        // QImage/jpeg (see fileio::generateQImage()). Auto matches the
        // fixed auto-stretch every module used before this property
        // existed.
        OST::ElementInt* i = new  OST::ElementInt("stretch", "Stretch mode", "10", "");
        i->lovAdd(0, "None");
        i->lovAdd(1, "Mild");
        i->lovAdd(2, "Auto");
        i->lovAdd(3, "Strong");
        i->setLovConstrained(true);
        i->setValue(2, false);
        i->setDirectEdit(true);
        i->setAutoUpdate(true);
        pmParms->addElt(i);
    }

    if (!pmParms->getElts()->contains("jpegquality"))
    {
        OST::ElementInt* i  = new  OST::ElementInt("jpegquality", "Jpeg quality", "20", "");
        i->setValue(100, false);
        i->setDirectEdit(true);
        i->setAutoUpdate(true);
        i->setMinMax(10, 100, false);
        i->setStep(10, false);
        i->setSlider(OST::SliderAndValue, false);
        pmParms->addElt(i);
    }

    return true;
}
bool IndiModule::defineMeAsImager()
{
    giveMeAParms("exposure");
    // Issue #237 - every other defineMeAsXXX() (Focuser/Guider/
    // Sequencer/Navigator) also gives its module a "signals"/state
    // property right after giveMeAParms(); this one never did, so
    // every imager-only module (Inspector, Polar) had no state
    // capability at all.
    giveMeAState();
    giveMeAnOptic();
    giveMeAnImage();

    OST::PropertyMulti * pm = getProperty("parms");
    pm->setRule(OST::SwitchsRule::Any);

    if (!getStore()["parms"]->getElts()->contains("exposure"))
    {
        OST::ElementFloat* f = new  OST::ElementFloat("exposure", "Exposure", "exp000", "");
        f->setValue(1, false);
        f->setDirectEdit(true);
        f->setAutoUpdate(true);
        f->setMinMax(0.00001, 900, false);
        f->setStep(0.001, false);
        f->setSlider(OST::SliderAndValue, false);
        pm->addElt(f);
    }



    if (!getStore()["parms"]->getElts()->contains("gain"))
    {
        OST::ElementInt* i  = new  OST::ElementInt("gain", "Gain", "exp020", "");
        i->setValue(50, false);
        i->setDirectEdit(true);
        i->setAutoUpdate(true);
        i->setMinMax(0, 1000, false);
        i->setStep(1, false);
        i->setSlider(OST::SliderAndValue, false);
        pm->addElt(i);
    }

    if (!getStore()["parms"]->getElts()->contains("offset"))
    {
        OST::ElementInt* i  = new  OST::ElementInt("offset", "Offset", "exp030", "");
        i->setValue(50, false);
        i->setDirectEdit(true);
        i->setAutoUpdate(true);
        i->setMinMax(0, 1000, false);
        i->setStep(1, false);
        i->setSlider(OST::SliderAndValue, false);
        pm->addElt(i);
    }

    if (!getStore()["parms"]->getElts()->contains("bitdepth"))
    {
        // OST-side 8/16-bit selector. There is no universal INDI property for
        // pixel bit depth, so this is applied best-effort at capture time via
        // CCD_CAPTURE_FORMAT when the driver supports it -- see
        // setCaptureFormat(). Cameras without it keep their native depth.
        OST::ElementInt* i = new  OST::ElementInt("bitdepth", "Bit depth", "exp040", "");
        i->lovAdd(8, "8 bits");
        i->lovAdd(16, "16 bits");
        i->setLovConstrained(true);
        i->setValue(16, false);
        i->setDirectEdit(true);
        i->setAutoUpdate(true);
        pm->addElt(i);
    }

    mIsImager = true;
    return true;

}
bool IndiModule::defineMeAsNavigator()
{
    giveMeAParms("exposure");
    giveMeAState();
    defineMeAsImager();
    giveMeATarget();
    giveMeAnActions();
    giveMeALocation();

    OST::PropertyMulti* pm  = getProperty("actions");
    pm->setRule(OST::SwitchsRule::AtMostOne);
    OST::ElementBool* b = new  OST::ElementBool("abortnavigator", "Abort navigator", "nav99", "");
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setPreIcon("stop");
    pm->addElt(b);
    b = new  OST::ElementBool("gototarget", "Center target", "nav00", "");
    b->setPreIcon("arrows_input");
    b->setDirectEdit(true);
    b->setValue(false, false);
    pm->addElt(b);
    // Issue #297 - plain slew, no iterative capture/solve/correct loop
    // afterwards (gototarget's own behavior once the slew completes) -
    // usable with any target, manually entered or loaded from a file.
    b = new  OST::ElementBool("gotosimple", "Goto target", "nav10", "");
    b->setPreIcon("north_east");
    b->setDirectEdit(true);
    b->setValue(false, false);
    pm->addElt(b);

    // Its own group: adding a target to the planner doesn't exclude a
    // goto the way gototarget/gotosimple/abortnavigator do with each
    // other, so it can't share their AtMostOne group - same level1
    // ("Actions") keeps it in the same frontend panel regardless.
    giveMeAnActionsGroup("planneractions", "Planner", "0001");
    OST::PropertyMulti* pmPlanner = getProperty("planneractions");
    pmPlanner->setRule(OST::SwitchsRule::AtMostOne);
    b = new  OST::ElementBool("addtoplanner", "Add to planner", "nav20", "");
    b->setPreIcon("event_upcoming");
    b->setDirectEdit(true);
    b->setValue(false, false);
    pmPlanner->addElt(b);

    OST::PropertyMulti* pmtarget  = getProperty("target");
    OST::ElementString* s = new  OST::ElementString("targetname", "Target name", "nav50", "");
    s->setDirectEdit(true);
    s->setAutoUpdate(true);
    pmtarget->addElt(s);
    OST::ElementFloat* f = new  OST::ElementFloat("targetra", "Target RA", "nav51", "");
    f->setDirectEdit(true);
    f->setAutoUpdate(true);
    pmtarget->addElt(f);
    f = new  OST::ElementFloat("targetde", "Target DEC", "nav52", "");
    f->setDirectEdit(true);
    f->setAutoUpdate(true);
    pmtarget->addElt(f);
    s = new  OST::ElementString("targetprofile", "Target profile", "nav53", "");
    s->setDirectEdit(true);
    s->setAutoUpdate(true);
    s->setGlobalLov("profiles-Sequencer", OST::LovScope::Controller);
    pmtarget->addElt(s);

    mIsNavigator = true;
    return true;

}
double IndiModule::getPixelSize(const QString &deviceName)
{
    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());
    if (!dp.isValid())
    {
        logError("%1 - Unable to find %2 device. Aborting.", {QString("getPixelSize"), deviceName});
        return 0;
    }
    if (!dp.isConnected())
    {
        logWarning("%1 - %2 not connected, trying to connect", {QString("getPixelSize"), deviceName});
        if (!connectDevice(deviceName)) return 0;
    }
    INDI::PropertyNumber prop = dp.getNumber("CCD_INFO");
    if (!prop.isValid())
    {
        logWarning("%1 - %2 has no CCD_INFO yet", {QString("getPixelSize"), deviceName});
        return 0;
    }
    auto *w = prop.findWidgetByName("CCD_PIXEL_SIZE");
    if (!w)
    {
        logWarning("%1 - %2's CCD_INFO has no CCD_PIXEL_SIZE widget", {QString("getPixelSize"), deviceName});
        return 0;
    }
    return w->getValue();
}
double IndiModule::getSampling()
{
    if (!isImager())
    {
        logWarning("%1 - module is not defined as an imager - defaults to 1", {QString("getSampling")});
        return 1;
    }
    // "camera" for most imaging modules, "guidecamera" for Guider - see
    // setFocalLengthAndDiameter()'s own comment, same role-naming issue.
    QString role = getProperty("devices")->getElts()->contains("camera") ? "camera" : "guidecamera";
    return 206 * getPixelSize(getString("devices", role)) / (getFloat("optic", "fl") * getFloat("optic", "red"));
}

bool IndiModule::giveMeADevice(QString name, QString label, INDI::BaseDevice::DRIVER_INTERFACE interface)
{
    giveMeAnEquipment();

    OST::PropertyMulti* pm = getProperty("devices");
    OST::ElementString* s = new  OST::ElementString(name, label, label, "");
    s->setPostIcon("refresh");
    switch (interface)
    {
        case INDI::BaseDevice::DRIVER_INTERFACE::GENERAL_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-GENERAL_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::CCD_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-CCD_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::TELESCOPE_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-TELESCOPE_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::GUIDER_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-GUIDER_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::FOCUSER_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-FOCUSER_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::FILTER_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-FILTER_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::GPS_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-GPS_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::WEATHER_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-WEATHER_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::DOME_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-DOME_INTERFACE");
            break;
        case INDI::BaseDevice::DRIVER_INTERFACE::AUX_INTERFACE:
            s->setGlobalLov("DRIVER_INTERFACE-AUX_INTERFACE");
            break;
        default:
            logWarning("%1 - unhandled interface type", {QString("giveMeADevice")});
            break;
    }

    s->setDirectEdit(true);
    s->setAutoUpdate(true);
    pm->addElt(s);
    return true;

}
bool IndiModule::giveMeAnOptic()
{
    if (getStore().contains("optic")) return false;

    OST::PropertyMulti* pm = new OST::PropertyMulti("optic", "Optic", OST::ReadWrite, "Optic", "", "0",
            true,
            false);
    createProperty(pm);

    OST::ElementFloat* f = new  OST::ElementFloat("fl", "Focal length", "1", "");
    f->setDirectEdit(true);
    f->setMinMax(1, 4000, false);
    f->setAutoUpdate(true);
    pm->addElt(f);
    OST::ElementFloat* d = new  OST::ElementFloat("diam", "Diameter", "2", "");
    d->setDirectEdit(true);
    d->setMinMax(1, 4000, false);
    d->setAutoUpdate(true);
    pm->addElt(d);
    OST::ElementFloat* r = new  OST::ElementFloat("red", "Reducer", "3", "");
    r->setDirectEdit(true);
    r->setMinMax(0.1, 10, false);
    r->setAutoUpdate(true);
    r->setValue(1);
    pm->addElt(r);
    OST::ElementString* o = new  OST::ElementString("optic", "Global optic", "0", "");
    o->setDirectEdit(true);
    o->setAutoUpdate(true);
    o->setValue("");
    o->setGlobalLov("optics", OST::LovScope::Controller);
    pm->addElt(o);
    mIsOptic = true;
    return true;

}
// Sets this module's own "optic" property from a named GlobalDatastore
// optic (focal length/diameter looked up by name) - factored out of
// onExternalEvent's "optic" SV handling so Controller::loadModule() can
// apply it once at module creation time too (ML's own optional
// globaloptic). No-op (returns false) on a module with no "optic"
// property, same as getEltString()'s own nullptr-safe pattern below.
// pSilentPush: Controller::loadModule() calls this synchronously while
// replaying a saved configuration, before this module's own INDI client
// has processed a single newDevice()/newProperty() callback - the
// camera is never going to be found yet, so push silently and let the
// newDevice()/newProperty() retries (indimodule.cpp, issue confirmed with
// gdb 2026-12-18) pick it up instead of logging a guaranteed-to-fail
// attempt. The explicit "optic" SV handler below keeps the loud push -
// that one runs after startup, when a failure is a real problem worth
// flagging.
bool IndiModule::applyOptic(const QString &pOpticName, bool pSilentPush)
{
    OST::ElementString *opticElt = getEltString("optic", "optic");
    if (!opticElt) return false;
    opticElt->setValue("", true);
    bool found = false;
    if (mGlobalDatastore && !pOpticName.isEmpty())
    {
        double focal    = mGlobalDatastore->getGridFloat("optics", "focal",    "name", pOpticName);
        double diameter = mGlobalDatastore->getGridFloat("optics", "diameter", "name", pOpticName);
        found = focal > 0.0;
        if (found)
            logInfo("Optics: %1 - focal %2 mm, diameter %3 mm", {pOpticName, focal, diameter});
        else
            logWarning("Optics '%1' not found in GlobalDatastore", {pOpticName});
        getEltFloat("optic", "fl")->setValue(focal);
        getEltFloat("optic", "diam")->setValue(diameter);
        opticElt->setValue(pOpticName);
    }
    // Mandatory for simulators to work
    if (pSilentPush)
        retryFocalLengthAndDiameterIfReady();
    else
        setFocalLengthAndDiameter();
    return found;
}
bool IndiModule::resolveFocalLengthAndDiameter(QString &outDevice, double &outFl, double &outDiam)
{
    // No "optic" property at all on a module that never calls
    // giveMeAnOptic() (most non-imager modules) - called unconditionally
    // from newDevice() below now, so skip quietly instead of logging a
    // "property optic not found" warning on every single device
    // definition for every one of those. getStore().contains() (unlike
    // getProperty()) never logs on a miss, so this stays quiet.
    if (!getStore().contains("optic"))
        return false;
    outFl = getFloat("optic", "fl");
    outDiam = getFloat("optic", "diam");
    // No "devices" property at all on a module that never calls
    // giveMeADevice() (indipanel/meteo/monitor) - called unconditionally
    // from newDevice() below now, so this has to stay safe there too.
    if (!getStore().contains("devices"))
        return false;
    OST::PropertyMulti *devices = getProperty("devices");
    // "camera" for most imaging modules, "guidecamera" for Guider (its own
    // camera role, disambiguated from a rig's main imaging camera) -
    // whichever this module actually has, if either.
    QString role = devices->getElts()->contains("camera") ? "camera" : "guidecamera";
    if (!devices->getElts()->contains(role))
        return false; // neither role exists here (e.g. a mount/dome-only module)
    outDevice = getString("devices", role);
    return !outDevice.isEmpty(); // empty - no device assigned to this role yet
}
bool IndiModule::setFocalLengthAndDiameter()
{
    QString dev;
    double fl, diam;
    if (!resolveFocalLengthAndDiameter(dev, fl, diam))
        return false;
    return setFocalLengthAndDiameter(dev, fl, diam);
}
void IndiModule::retryFocalLengthAndDiameterIfReady()
{
    // newDevice()/newProperty() call this on every single device/property
    // discovered anywhere on the server, as a retry for the startup race
    // documented on setFocalLengthAndDiameter()'s own callers below - most
    // of those calls are for an unrelated device, or land before the one
    // this module cares about is actually ready. Checking readiness here
    // first keeps that silent, instead of letting setFocalLengthAndDiameter()
    // call through to sendModNewNumber() and log an "Unable to find"/
    // "introuvable" error on every guess that was always going to miss.
    QString dev;
    double fl, diam;
    if (!resolveFocalLengthAndDiameter(dev, fl, diam))
        return;
    INDI::BaseDevice dp = getDevice(dev.toStdString().c_str());
    if (!dp.isValid() || !dp.getNumber("SCOPE_INFO").isValid())
        return; // not there yet - the next newDevice()/newProperty() retries
    setFocalLengthAndDiameter(dev, fl, diam);
}

bool IndiModule::setFocalLengthAndDiameter(QString device, double fl, double diam)
{
    //logDebug("setFocalLengthAndDiameter %1 %2 %3", {device, fl, diam});

    if (fl < 1)
    {
        logWarning("SetFocalLength failed, invalid focal length %1", {fl});
        return false;
    }
    if (diam < 1)
    {
        logWarning("SetFocalLength failed, invalid diameter %1", {diam});
        return false;
    }
    // Issue #276 - a missing/unreachable device here used to only get
    // this one logWarning, with no module-level signal at all: a shoot
    // gated behind this call (Inspector/Navigator/Allsky) never even
    // reached requestCapture()'s own watchdog for the exact same
    // device. Flagged generically here instead of duplicating the same
    // check in each of those modules - safe outside a shoot context
    // too (e.g. an optic change), since it only touches the module's
    // own error state, never the capture progress bar/timer.
    if (!sendModNewNumber(device, "SCOPE_INFO", "APERTURE", diam))
    {
        logWarning("SetFocalLength failed %1 %2 %3", {"SCOPE_INFO", "APERTURE", diam});
        setStateEvent(OST::Error, "opticsfailed", "opticsfailed", "Could not reach " + device);
        return false;
    }
    if (!sendModNewNumber(device, "SCOPE_INFO", "FOCAL_LENGTH", fl))
    {
        logWarning("SetFocalLength failed %1 %2 %3", {"SCOPE_INFO", "FOCAL_LENGTH", fl});
        setStateEvent(OST::Error, "opticsfailed", "opticsfailed", "Could not reach " + device);
        return false;
    }
    return true;

}

bool IndiModule::giveMeAnEquipment()
{

    if (!getStore().contains("devices"))
    {
        OST::PropertyMulti* pm = new OST::PropertyMulti("devices", "Devices", OST::ReadWrite, "Devices", "", "222Parms333",
                true,
                false);
        createProperty(pm);
    }
    if (!getProperty("devices")->getElts()->contains("equipments"))
    {
        OST::ElementString* e = new  OST::ElementString("equipments", "Global equipment set", "01", "");
        e->setGlobalLov("equipments", OST::LovScope::Controller);
        e->setDirectEdit(true);
        e->setAutoUpdate(true);
        getProperty("devices")->addElt(e);

    }
    return true;
}
// Resolves one named rig's own rows (GlobalDatastore "equipments" grid)
// against whichever of this module's own "devices" elements actually
// exist, and fills those - factored out of onExternalEvent's "devices".
// "equipments" SV handling so Controller::loadModule() can apply the
// same rig once at module creation time too (ML's own optional
// globaldevices). A role with no matching element on this module (e.g.
// "mount" on a module with no mount device at all) is silently skipped,
// same "whatever this module type actually declared" reasoning as
// applyOptic()/applyLocation() above - no per-module-type role table
// kept in sync by hand on either side.
bool IndiModule::applyEquipmentSet(const QString &pEquipmentName)
{
    disconnectIndi();
    // Switching the whole equipment set bypasses the single-device
    // "devices"."camera"/"mount"/"focuser" external-event blocks below
    // (this path sets those elements internally, which doesn't replay
    // as a fresh external event) - drop the previous set's mirrored
    // controls here too, the same way, so they don't linger under the
    // new equipment set forever.
    if (mWantCameraControls && !mLastCameraDevice.isEmpty())
    {
        for (const QString &name : mLastCameraControlProperties)
            deleteOstProperty(name);
        mLastCameraControlProperties.clear();
        mLastCameraDevice.clear();
    }
    if (mWantMountControls && !mLastMountDevice.isEmpty())
    {
        for (const QString &name : MOUNT_CONTROL_PROPERTIES)
            deleteOstProperty(name);
        mLastMountDevice.clear();
    }
    if (mWantFocuserControls && !mLastFocuserDevice.isEmpty())
    {
        for (const QString &name : FOCUSER_CONTROL_PROPERTIES)
            deleteOstProperty(name);
        mLastFocuserDevice.clear();
    }
    bool found = false;
    if (mGlobalDatastore && !pEquipmentName.isEmpty())
    {
        if (getProperty("devices")->getElts()->contains("camera")) getEltString("devices", "camera")->setValue("");
        if (getProperty("devices")->getElts()->contains("mount")) getEltString("devices", "mount")->setValue("");
        if (getProperty("devices")->getElts()->contains("focuser")) getEltString("devices", "focuser")->setValue("");
        if (getProperty("devices")->getElts()->contains("filter")) getEltString("devices", "filter")->setValue("");
        if (getProperty("devices")->getElts()->contains("guidecamera")) getEltString("devices", "guidecamera")->setValue("");
        if (getProperty("devices")->getElts()->contains("guidest4")) getEltString("devices", "guidest4")->setValue("");
        if (getProperty("devices")->getElts()->contains("gps")) getEltString("devices", "gps")->setValue("");
        if (getProperty("devices")->getElts()->contains("dome")) getEltString("devices", "dome")->setValue("");
        if (getProperty("devices")->getElts()->contains("weather")) getEltString("devices", "weather")->setValue("");
        if (getProperty("devices")->getElts()->contains("equipments")) getEltString("devices", "equipments")->setValue("");
        // "equipments" is one row per device (name/device/role, issue #368
        // follow-up) rather than one row per rig with a fixed column per
        // role - equipmentRoleDevice() below scans the rig's own rows for
        // the one of each role. A rig can have several devices of the
        // same role on purpose (e.g. two cameras): there is no way to
        // guess which one this module instance wants, so an ambiguous
        // role is left empty and warned about instead, for the user to
        // set directly on the module.
        auto resolve = [&](const QString &role)
        {
            bool ambiguous = false;
            QString device = equipmentRoleDevice(mGlobalDatastore, pEquipmentName, role, found, ambiguous);
            if (ambiguous)
                logWarning("Equipments '%1' has several '%2' devices: set it directly on this module", {pEquipmentName, role});
            return device;
        };
        QString camera = resolve("camera");
        QString mount = resolve("mount");
        QString focuser = resolve("focuser");
        QString filter = resolve("filter");
        QString guidecamera = resolve("guidecamera");
        QString guidest4 = resolve("guidest4");
        QString gps = resolve("gps");
        QString dome = resolve("dome");
        QString weather = resolve("weather");
        if (found)
        {
            logInfo("Equipments: %1", {pEquipmentName});
            // This module's own record of which rig it was last applied
            // from - read back by Controller::saveConf() (CS) via
            // currentGlobalAssignments() below, so snapshotting the
            // session carries the rig forward too, not just its
            // individual devices.
            if (getProperty("devices")->getElts()->contains("equipments")) getEltString("devices", "equipments")->setValue(pEquipmentName);
        }
        else
            logWarning("Equipments '%1' not found in GlobalDatastore", {pEquipmentName});
        if (getProperty("devices")->getElts()->contains("camera")) getEltString("devices", "camera")->setValue(camera);
        if (getProperty("devices")->getElts()->contains("dome")) getEltString("devices", "dome")->setValue(dome);
        if (getProperty("devices")->getElts()->contains("weather")) getEltString("devices", "weather")->setValue(weather);
        if (getProperty("devices")->getElts()->contains("mount")) getEltString("devices", "mount")->setValue(mount);
        if (getProperty("devices")->getElts()->contains("focuser")) getEltString("devices", "focuser")->setValue(focuser);
        if (getProperty("devices")->getElts()->contains("filter")) getEltString("devices", "filter")->setValue(filter);
        if (getProperty("devices")->getElts()->contains("guidecamera")) getEltString("devices", "guidecamera")->setValue(guidecamera);
        if (getProperty("devices")->getElts()->contains("guidest4")) getEltString("devices", "guidest4")->setValue(guidest4);
        if (getProperty("devices")->getElts()->contains("gps")) getEltString("devices", "gps")->setValue(gps);

        // A rig no longer carries which INDI server to talk to (the old
        // "host" column is dropped, deferred to its own property - see
        // globaldatastore.json) - "server" keeps whatever this module
        // already had (defaults to localhost:7624, libs/indimodule.json)
        // instead of being reset here.
    }
    connectIndi();
    return found;
}
QVariantMap IndiModule::currentGlobalAssignments()
{
    QVariantMap result;
    if (getStore().contains("optic")) result["globaloptic"] = getString("optic", "optic");
    if (getStore().contains("devices") && getProperty("devices")->getElts()->contains("equipments"))
        result["globaldevices"] = getString("devices", "equipments");
    if (getStore().contains("location")) result["globallocation"] = getString("location", "location");
    return result;
}
bool IndiModule::giveMeALocation()
{
    if (!getStore().contains("location"))
    {
        OST::PropertyMulti* pm = new OST::PropertyMulti("location", "Location", OST::ReadWrite, "Location", "", "222Parms333",
                true,
                false);
        createProperty(pm);

        OST::ElementString* e = new  OST::ElementString("location", "Available locations", "01", "");
        e->setGlobalLov("locations", OST::LovScope::Controller);
        e->setDirectEdit(true);
        e->setAutoUpdate(true);
        pm->addElt(e);

        OST::ElementFloat* f = new  OST::ElementFloat("lat", "Latitude", "10", "");
        f->setMinMax(-90, 90, false);
        f->setDirectEdit(true);
        f->setAutoUpdate(true);
        pm->addElt(f);

        f = new  OST::ElementFloat("lon", "Longitude", "20", "");
        f->setMinMax(-180, 180, false);
        f->setDirectEdit(true);
        f->setAutoUpdate(true);
        pm->addElt(f);

        f = new  OST::ElementFloat("alt", "Altitude", "30", "");
        f->setDirectEdit(true);
        f->setAutoUpdate(true);
        pm->addElt(f);

    }
    return true;

}
// Sets this module's own "location" property from a named
// GlobalDatastore location (lat/lon/alt looked up by name) - same
// factoring-out reasoning as applyOptic() above, for ML's own optional
// globallocation.
bool IndiModule::applyLocation(const QString &pLocationName)
{
    OST::ElementString *locationElt = getEltString("location", "location");
    if (!locationElt) return false;
    locationElt->setValue("", true);
    if (!mGlobalDatastore || pLocationName.isEmpty()) return false;
    double lat = mGlobalDatastore->getGridFloat("locations", "lat", "name", pLocationName);
    double lon = mGlobalDatastore->getGridFloat("locations", "lon", "name", pLocationName);
    double alt = mGlobalDatastore->getGridFloat("locations", "alt", "name", pLocationName);
    getEltFloat("location", "lat")->setValue(lat);
    getEltFloat("location", "lon")->setValue(lon);
    getEltFloat("location", "alt")->setValue(alt);
    locationElt->setValue(pLocationName);
    return true;
}

bool IndiModule::giveMeAnActions()
{
    return giveMeAnActionsGroup("actions", "Actions");
}
bool IndiModule::giveMeAnActionsGroup(const QString &key, const QString &label, const QString &order)
{
    // Same level1 ("Actions") as giveMeAnActions()'s own "actions" property -
    // the frontend groups every property sharing a level1 into the same
    // panel (issue #300), so a module can add further button groups here
    // under a distinct key without a second bespoke panel.
    if (!getStore().contains(key))
    {
        OST::PropertyMulti* pm = new OST::PropertyMulti(key, label, OST::ReadWrite, "Actions", "", order,
                false,
                false);
        createProperty(pm);
    }
    return true;
}
bool IndiModule::giveMeATarget()
{
    if (!getStore().contains("target"))
    {
        OST::PropertyMulti* pm = new OST::PropertyMulti("target", "Target", OST::ReadWrite, "Target", "", "0500",
                false,
                false);
        createProperty(pm);
    }
    return true;
}
void IndiModule::giveMeMountControls()
{
    mWantMountControls = true;
}

void IndiModule::giveMeAFocuser()
{
    mWantFocuserControls = true;
    giveMeADevice("focuser", "Focuser", INDI::BaseDevice::FOCUSER_INTERFACE);
}

// Unlike giveMeAFocuser(), does NOT call giveMeADevice("camera", ...)
// itself - every caller already does, under its own label (own comment,
// indimodule.h), so "devices"."camera" is already defined by the time
// isCameraControlProperty() below reads it.
void IndiModule::giveMeCameraControls()
{
    mWantCameraControls = true;
}

void IndiModule::giveMeAFilterWheel()
{
    mWantFilterControls = true;
    giveMeADevice("filter", "Filter wheel", INDI::BaseDevice::FILTER_INTERFACE);
}

// Mount and focuser controls are deliberately NOT a single generic
// "device control" mechanism sharing one matcher/one builder - that
// shared version computed its own mount/focuser distinction by comparing
// property.getDeviceName() against getString("devices", "mount"), which
// crashes (Datastore::getString() dereferences a null element) on any
// module that calls giveMeAFocuser() without also calling
// giveMeMountControls(): "devices" never got a "mount" element defined
// for it at all in that case, confirmed live (SIGSEGV, Focuser Simulator/
// FOCUS_MOTION, Focus module). Two fully independent pairs instead - each
// knows only its own device key and its own property list, nothing to
// get wrong about which one a given property belongs to.
bool IndiModule::isMountControlProperty(INDI::Property property, QString &matchedName)
{
    if (!mWantMountControls) return false;
    if (QString(property.getDeviceName()) != getString("devices", "mount")) return false;
    QString name = property.getName();
    if (!MOUNT_CONTROL_PROPERTIES.contains(name)) return false;
    matchedName = name;
    return true;
}

bool IndiModule::isFocusControlProperty(INDI::Property property, QString &matchedName)
{
    if (!mWantFocuserControls) return false;
    if (QString(property.getDeviceName()) != getString("devices", "focuser")) return false;
    QString name = property.getName();
    if (!FOCUSER_CONTROL_PROPERTIES.contains(name)) return false;
    matchedName = name;
    return true;
}

bool IndiModule::isCameraControlProperty(INDI::Property property, QString &matchedName)
{
    if (!mWantCameraControls) return false;
    if (QString(property.getDeviceName()) != getString("devices", "camera")) return false;
    QString name = property.getName();
    if (CAMERA_CONTROL_PROPERTIES.contains(name))
    {
        matchedName = name;
        return true;
    }
    // Not one of the known, fixed property names above - but it might
    // still be a vendor's own standalone gain/offset property under
    // whatever name that vendor picked (see CAMERA_CONTROL_PROPERTIES'
    // own comment). Detect that generically by element name/label instead
    // of trying to keep a whitelist of every vendor's naming in sync.
    INDI::PropertyNumber n = property;
    if (n.isValid())
    {
        for (unsigned int i = 0; i < n.count(); i++)
        {
            if (isCameraNumberElement(n[i].getName(), n[i].getLabel(), "gain") ||
                    isCameraNumberElement(n[i].getName(), n[i].getLabel(), "offset"))
            {
                matchedName = name;
                return true;
            }
        }
    }
    return false;
}

bool IndiModule::isFilterControlProperty(INDI::Property property, QString &matchedName)
{
    if (!mWantFilterControls) return false;
    if (QString(property.getDeviceName()) != getString("devices", "filter")) return false;
    if (QString(property.getName()) != "FILTER_SLOT") return false;
    matchedName = "FILTER_SLOT";
    return true;
}

// Builds the OST mirror of one mount-control INDI property (switch or
// number - see MOUNT_CONTROL_PROPERTIES' own comment on EQUATORIAL_EOD_COORD)
// exactly as IndiPanel's own onNewProperty() does for each type. Plural
// name (matches createFocusControlProperties()) even though it currently
// builds one property per call - this is expected to grow its own
// mount-specific behavior over time (e.g. the NSEW consolidation idea
// discussed and deferred for issue #284), which createFocusControlProperties()
// has no reason to share.
void IndiModule::createMountControlProperties(INDI::Property property, const QString &name)
{
    // Issue #294 - the whole body is deferred, same reasoning as
    // IndiPanel::onNewProperty(): PropertyMulti/ElementBase take their Qt
    // thread affinity from whichever thread calls `new` on them, and need
    // that to be the main thread, not this INDI client's own socket
    // thread (no Qt event loop there - see invokeOnMainThread()'s own
    // comment in indimodule.h).
    if (getStore().contains(name)) return;
    invokeOnMainThread([this, property, name]()
    {
        QString dev = property.getDeviceName();
        if (getStore().contains(name)) return;

        OST::PropertyMulti* p = new OST::PropertyMulti(name, property.getLabel(),
                OST::IntToPermission(property.getPermission()),
                "mountcontrol", "Mount controls", "0", false, false);
        p->setFreeValue(dev);
        p->setState(OST::IntToState(property.getState()), false);

        INDI::PropertySwitch s = property;
        INDI::PropertyNumber n = property;
        if (s.isValid())
        {
            for (unsigned int i = 0; i < s.count(); i++)
            {
                OST::ElementBool* v = new OST::ElementBool(s[i].getName(), s[i].label, QString::number(i), s[i].label);
                v->setValue(s[i].s == ISS_ON, false);
                p->addElt(v);
            }
            p->setRule(OST::IntToRule(s.getRule()));
        }
        else if (n.isValid())
        {
            for (unsigned int i = 0; i < n.count(); i++)
            {
                OST::ElementFloat* v = new OST::ElementFloat(n[i].getName(), n[i].label, QString::number(i), n[i].label);
                v->setValue(n[i].getValue(), false);
                v->setStep(n[i].step, false);
                v->setFormat(n[i].format, false);
                p->addElt(v);
            }
        }
        else
        {
            logWarning("%1 - %2/%3 is neither a switch nor a number property, ignoring", {QString("giveMeMountControls"), dev, name});
            delete p;
            return;
        }
        createProperty(p);
    });
}

void IndiModule::disableMountControls()
{
    if (!mWantMountControls) return;
    for (const QString &name : MOUNT_CONTROL_PROPERTIES)
    {
        // TELESCOPE_ABORT_MOTION stays enabled - disabling it along with
        // everything else would remove the user's own way to bail out of
        // whatever automated routine called this (issue #363).
        if (name == "TELESCOPE_ABORT_MOTION") continue;
        if (getStore().contains(name)) getProperty(name)->disable();
    }
}
void IndiModule::enableMountControls()
{
    if (!mWantMountControls) return;
    for (const QString &name : MOUNT_CONTROL_PROPERTIES)
    {
        if (getStore().contains(name)) getProperty(name)->enable();
    }
}

// Builds the OST mirror of one focuser-control INDI property (switch or
// number - see FOCUSER_CONTROL_PROPERTIES' own comment) exactly as
// IndiPanel's own onNewProperty() does for each type. See
// createMountControlProperties()'s own comment for why this is a separate
// function rather than one shared with it.
void IndiModule::createFocusControlProperties(INDI::Property property, const QString &name)
{
    // Issue #294 - deferred whole, see createMountControlProperties()'s
    // own comment just above.
    if (getStore().contains(name)) return;
    invokeOnMainThread([this, property, name]()
    {
        QString dev = property.getDeviceName();
        if (getStore().contains(name)) return;

        OST::PropertyMulti* p = new OST::PropertyMulti(name, property.getLabel(),
                OST::IntToPermission(property.getPermission()),
                "focusercontrol", "Focuser controls", "0", false, false);
        p->setFreeValue(dev);
        p->setState(OST::IntToState(property.getState()), false);

        INDI::PropertySwitch s = property;
        INDI::PropertyNumber n = property;
        if (s.isValid())
        {
            for (unsigned int i = 0; i < s.count(); i++)
            {
                OST::ElementBool* v = new OST::ElementBool(s[i].getName(), s[i].label, QString::number(i), s[i].label);
                v->setValue(s[i].s == ISS_ON, false);
                p->addElt(v);
            }
            p->setRule(OST::IntToRule(s.getRule()));
        }
        else if (n.isValid())
        {
            for (unsigned int i = 0; i < n.count(); i++)
            {
                OST::ElementFloat* v = new OST::ElementFloat(n[i].getName(), n[i].label, QString::number(i), n[i].label);
                v->setValue(n[i].getValue(), false);
                v->setStep(n[i].step, false);
                v->setFormat(n[i].format, false);
                // Editable inline (issue #284) - just this one: typing a
                // value in ABS_FOCUS_POSITION commands an absolute move
                // directly, same as the switches above already do via
                // their own custom widgets. REL_FOCUS_POSITION stays
                // directedit: false - the frontend's own step control
                // keeps its step size in a plain local field instead
                // (unsuited to editing through this property directly:
                // any edit here would immediately move the focuser, not
                // just change a number to use on the next +/- click).
                if (name == "ABS_FOCUS_POSITION")
                    v->setDirectEdit(true);
                p->addElt(v);
            }
        }
        else
        {
            logWarning("%1 - %2/%3 is neither a switch nor a number property, ignoring", {QString("giveMeAFocuser"), dev, name});
            delete p;
            return;
        }
        createProperty(p);
    });
}

void IndiModule::disableFocusControls()
{
    if (!mWantFocuserControls) return;
    for (const QString &name : FOCUSER_CONTROL_PROPERTIES)
    {
        // FOCUS_ABORT_MOTION stays enabled - disabling it along with
        // everything else would remove the user's own way to bail out of
        // whatever automated routine called this (issue #363).
        if (name == "FOCUS_ABORT_MOTION") continue;
        if (getStore().contains(name)) getProperty(name)->disable();
    }
}
void IndiModule::enableFocusControls()
{
    if (!mWantFocuserControls) return;
    for (const QString &name : FOCUSER_CONTROL_PROPERTIES)
    {
        if (getStore().contains(name)) getProperty(name)->enable();
    }
}

// Builds the OST mirror of FILTER_SLOT - unlike createMountControlProperties()/
// createFocusControlProperties(), always exactly one property with exactly
// one element (FILTER_SLOT_VALUE), so no generic switch/number loop: just
// that one ElementInt, LOV-constrained and directly editable (same
// reasoning as ABS_FOCUS_POSITION's own setDirectEdit(true)), with its LOV
// populated right away from this device's current FILTER_NAME (issue #362).
void IndiModule::createFilterControlProperties(INDI::Property property, const QString &name)
{
    if (getStore().contains(name)) return;
    invokeOnMainThread([this, property, name]()
    {
        QString dev = property.getDeviceName();
        if (getStore().contains(name)) return;

        INDI::PropertyNumber n = property;
        if (!n.isValid() || n.count() == 0)
        {
            logWarning("%1 - %2/%3 is not a number property, ignoring", {QString("giveMeAFilterWheel"), dev, name});
            return;
        }

        OST::PropertyMulti* p = new OST::PropertyMulti(name, property.getLabel(),
                OST::IntToPermission(property.getPermission()),
                "filtercontrol", "Filter wheel controls", "0", false, false);
        p->setFreeValue(dev);
        p->setState(OST::IntToState(property.getState()), false);

        OST::ElementInt* v = new OST::ElementInt(n[0].getName(), n[0].label, "0", n[0].label);
        v->setLovConstrained(true);
        v->setDirectEdit(true);
        QMap<int, QString> lov = filterWheelLov();
        for (auto it = lov.constBegin(); it != lov.constEnd(); ++it)
            v->lovAdd(it.key(), it.value());
        v->setValue((int)n[0].getValue(), false);
        p->addElt(v);
        createProperty(p);
    });
}

// Re-populates FILTER_SLOT's own LOV from FILTER_NAME - called whenever
// FILTER_NAME is (re)defined (newProperty()/updateProperty() below),
// including the "redefined in place once the driver's saved config loads"
// case sequencer.cpp/dofassistant.cpp/navigator.cpp each had to discover
// and fix independently (issue #362). A no-op before FILTER_SLOT's own
// mirror exists yet - createFilterControlProperties() above already reads
// FILTER_NAME fresh at creation time, so there is nothing stale to fix in
// that case.
void IndiModule::refreshFilterWheelLov()
{
    if (!mWantFilterControls) return;
    if (!getStore().contains("FILTER_SLOT")) return;
    invokeOnMainThread([this]()
    {
        if (!getStore().contains("FILTER_SLOT")) return;
        QMap<int, QString> lov = filterWheelLov();
        if (lov.isEmpty()) return;

        OST::ElementInt* v = getEltInt("FILTER_SLOT", "FILTER_SLOT_VALUE");
        if (!v) return;
        v->lovClear();
        for (auto it = lov.constBegin(); it != lov.constEnd(); ++it)
            v->lovAdd(it.key(), it.value());
    });
}

// See this method's own doc comment (indimodule.h) - standalone, does not
// require giveMeAFilterWheel() to have been called.
QMap<int, QString> IndiModule::filterWheelLov()
{
    QMap<int, QString> lov;
    INDI::BaseDevice dp = getDevice(getString("devices", "filter").toStdString().c_str());
    if (!dp.isValid()) return lov;
    INDI::PropertyText txt = dp.getText("FILTER_NAME");
    if (!txt.isValid()) return lov;
    for (unsigned int i = 0; i < txt.count(); i++)
        lov[(int)(i + 1)] = txt[i].getText();
    return lov;
}

void IndiModule::disableFilterControls()
{
    if (!mWantFilterControls) return;
    if (getStore().contains("FILTER_SLOT")) getProperty("FILTER_SLOT")->disable();
}
void IndiModule::enableFilterControls()
{
    if (!mWantFilterControls) return;
    if (getStore().contains("FILTER_SLOT")) getProperty("FILTER_SLOT")->enable();
}

bool IndiModule::moveFilter(int slot)
{
    QString filterDevice = getString("devices", "filter");
    if (filterDevice.isEmpty() || !getDevice(filterDevice.toStdString().c_str()).isValid() || slot <= 0)
        return false;
    // Does not require giveMeAFilterWheel() to have been called - validates
    // against filterWheelLov() directly rather than the FILTER_SLOT mirror's
    // own LOV, so callers with their own bespoke filter LOV (sequencer.cpp,
    // dofassistant.cpp, navigator.cpp) can use this without opting into the
    // generic mirror too.
    QMap<int, QString> lov = filterWheelLov();
    if (!lov.isEmpty() && !lov.contains(slot))
    {
        logWarning("moveFilter: slot %1 is not valid on this wheel - not sending FILTER_SLOT", {QString::number(slot)});
        return false;
    }
    sendModNewNumber(filterDevice, "FILTER_SLOT", "FILTER_SLOT_VALUE", slot);
    return true;
}
bool IndiModule::moveFilter(const QString &name)
{
    int slot = filterWheelLov().key(name, -1);
    if (slot < 0) return false;
    return moveFilter(slot);
}

// Builds the OST mirror of one camera-control INDI property (switch or
// number - see CAMERA_CONTROL_PROPERTIES' own comment) exactly as
// createFocusControlProperties() does. See createMountControlProperties()'s
// own comment for why this is a separate function rather than one shared
// with mount/focuser.
void IndiModule::createCameraControlProperties(INDI::Property property, const QString &name)
{
    // Issue #294 - deferred whole, see createMountControlProperties()'s
    // own comment above.
    if (getStore().contains(name)) return;
    invokeOnMainThread([this, property, name]()
    {
        QString dev = property.getDeviceName();
        if (getStore().contains(name)) return;
        // This code runs later, on the main thread. The user can select
        // another camera before it runs. In that case, do not create the
        // mirror: it belongs to the old camera.
        if (dev != getString("devices", "camera")) return;

        OST::PropertyMulti* p = new OST::PropertyMulti(name, property.getLabel(),
                OST::IntToPermission(property.getPermission()),
                "cameracontrol", "Camera controls", "0", false, false);
        p->setFreeValue(dev);
        p->setState(OST::IntToState(property.getState()), false);

        INDI::PropertySwitch s = property;
        INDI::PropertyNumber n = property;
        if (s.isValid())
        {
            for (unsigned int i = 0; i < s.count(); i++)
            {
                OST::ElementBool* v = new OST::ElementBool(s[i].getName(), s[i].label, QString::number(i), s[i].label);
                v->setValue(s[i].s == ISS_ON, false);
                p->addElt(v);
            }
            p->setRule(OST::IntToRule(s.getRule()));
        }
        else if (n.isValid())
        {
            for (unsigned int i = 0; i < n.count(); i++)
            {
                OST::ElementFloat* v = new OST::ElementFloat(n[i].getName(), n[i].label, QString::number(i), n[i].label);
                v->setValue(n[i].getValue(), false);
                v->setMinMax(n[i].getMin(), n[i].getMax(), false);
                v->setStep(n[i].step, false);
                v->setFormat(n[i].format, false);
                p->addElt(v);
            }
        }
        else
        {
            logWarning("%1 - %2/%3 is neither a switch nor a number property, ignoring", {QString("giveMeCameraControls"), dev, name});
            delete p;
            return;
        }
        createProperty(p);
        // Record the mirror here, because every mirror is created here.
        // The cleanup on a camera or equipment change uses this list. A
        // mirror that is not in the list is never deleted.
        if (!mLastCameraControlProperties.contains(name)) mLastCameraControlProperties.append(name);
        mLastCameraDevice = dev;
    });
}

void IndiModule::disableCameraControls()
{
    if (!mWantCameraControls) return;
    // Use mLastCameraControlProperties, not CAMERA_CONTROL_PROPERTIES.
    // It contains all mirrors of the current camera. The fixed list does
    // not contain the gain/offset properties found by
    // isCameraControlProperty().
    for (const QString &name : mLastCameraControlProperties)
    {
        // CCD_ABORT_EXPOSURE stays enabled - disabling it along with
        // everything else would remove the user's own way to bail out of
        // whatever automated routine called this (issue #363).
        if (name == "CCD_ABORT_EXPOSURE") continue;
        if (getStore().contains(name)) getProperty(name)->disable();
    }
}
void IndiModule::enableCameraControls()
{
    if (!mWantCameraControls) return;
    for (const QString &name : mLastCameraControlProperties)
    {
        if (getStore().contains(name)) getProperty(name)->enable();
    }
}
