#include "indibusclient.h"
#include <cstring>

IndiBusClient::IndiBusClient(QObject *parent) : QObject(parent)
{
}

void IndiBusClient::serverConnected()
{
    emit busConnected();
}

void IndiBusClient::serverDisconnected(int exitCode)
{
    Q_UNUSED(exitCode);
    _connectedDevices.clear();
    emit busDisconnected();
}

void IndiBusClient::newDevice(INDI::BaseDevice dp)
{
    emit deviceRegistered(QString(dp.getDeviceName()));
}

void IndiBusClient::removeDevice(INDI::BaseDevice dp)
{
    _connectedDevices.remove(QString(dp.getDeviceName()));
    emit deviceGone(QString(dp.getDeviceName()));
}

void IndiBusClient::requestConnectDevice(const QString &deviceName)
{
    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());
    INDI::PropertySwitch prop = dp.getSwitch("CONNECTION");
    if (!prop.isValid())
        return;
    for (std::size_t i = 0; i < prop.size(); i++)
        prop[i].setState(strcmp(prop[i].name, "CONNECT") == 0 ? ISS_ON : ISS_OFF);
    sendNewSwitch(prop);
}

void IndiBusClient::requestDisconnectDevice(const QString &deviceName)
{
    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());
    INDI::PropertySwitch prop = dp.getSwitch("CONNECTION");
    if (!prop.isValid())
        return;
    for (std::size_t i = 0; i < prop.size(); i++)
        prop[i].setState(strcmp(prop[i].name, "DISCONNECT") == 0 ? ISS_ON : ISS_OFF);
    sendNewSwitch(prop);
}

void IndiBusClient::requestLoadConfig(const QString &deviceName)
{
    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());
    INDI::PropertySwitch prop = dp.getSwitch("CONFIG_PROCESS");
    if (!prop.isValid())
        return;
    for (std::size_t i = 0; i < prop.size(); i++)
        prop[i].setState(strcmp(prop[i].name, "CONFIG_LOAD") == 0 ? ISS_ON : ISS_OFF);
    sendNewSwitch(prop);
}

void IndiBusClient::requestSetPort(const QString &deviceName, const QString &port)
{
    INDI::BaseDevice dp = getDevice(deviceName.toStdString().c_str());
    INDI::PropertyText prop = dp.getText("DEVICE_PORT");
    if (!prop.isValid())
        return;
    for (std::size_t i = 0; i < prop.size(); i++)
        if (strcmp(prop[i].name, "PORT") == 0)
            prop[i].setText(port.toStdString().c_str());
    sendNewText(prop);
}

void IndiBusClient::updateProperty(INDI::Property property)
{
    if (strcmp(property.getName(), "CONNECTION") != 0) return;
    INDI::PropertySwitch sw = property;
    if (!sw.isValid()) return;
    QString deviceName(property.getDeviceName());
    bool nowConnected = false;
    for (std::size_t i = 0; i < sw.size(); i++)
        if (strcmp(sw[i].name, "CONNECT") == 0 && sw[i].s == ISS_ON)
            nowConnected = true;

    if (!nowConnected)
    {
        _connectedDevices.remove(deviceName);
        return;
    }
    // Only a genuine OFF->ON transition, never a re-announce of a state
    // that never actually changed (IndiModule::connectDevice() resends
    // CONNECT=ON unconditionally on every call, confirmed live to
    // retrigger this on an already-connected device).
    if (_connectedDevices.contains(deviceName)) return;
    _connectedDevices.insert(deviceName);
    emit deviceConnected(deviceName);
}
