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
    emit busDisconnected();
}

void IndiBusClient::newDevice(INDI::BaseDevice dp)
{
    emit deviceRegistered(QString(dp.getDeviceName()));
}

void IndiBusClient::removeDevice(INDI::BaseDevice dp)
{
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

void IndiBusClient::updateProperty(INDI::Property property)
{
    if (strcmp(property.getName(), "CONNECTION") != 0) return;
    INDI::PropertySwitch sw = property;
    if (!sw.isValid()) return;
    for (std::size_t i = 0; i < sw.size(); i++)
    {
        if (strcmp(sw[i].name, "CONNECT") == 0 && sw[i].s == ISS_ON)
        {
            emit deviceConnected(QString(property.getDeviceName()));
            return;
        }
    }
}
