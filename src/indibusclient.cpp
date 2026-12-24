#include "indibusclient.h"
#include <QDateTime>
#include <QRegularExpression>
#include <QTimeZone>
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

void IndiBusClient::emitHealth(INDI::Property property)
{
    const QString deviceName(property.getDeviceName());
    if (strcmp(property.getName(), "CONNECTION") == 0)
    {
        INDI::PropertySwitch sw = property;
        if (!sw.isValid()) return;
        bool on = false;
        for (std::size_t i = 0; i < sw.size(); i++)
            if (strcmp(sw[i].name, "CONNECT") == 0 && sw[i].s == ISS_ON)
                on = true;
        QString connection;
        switch (sw.getState())
        {
            case IPS_ALERT:
                connection = "error";
                break;
            case IPS_BUSY:
                connection = "connecting";
                break;
            default:
                connection = on ? "connected" : "disconnected";
                break;
        }
        emit deviceConnectionChanged(deviceName, connection);
    }
    else if (strcmp(property.getName(), "DRIVER_INFO") == 0)
    {
        INDI::PropertyText txt = property;
        if (!txt.isValid()) return;
        QString exec, version;
        uint interfaces = 0;
        for (std::size_t i = 0; i < txt.size(); i++)
        {
            const char *name = txt[i].getName();
            const QString value = QString(txt[i].getText()).trimmed();
            if (strcmp(name, "DRIVER_EXEC") == 0) exec = value;
            else if (strcmp(name, "DRIVER_VERSION") == 0) version = value;
            // Parsed from the text: getDriverInterface() returns uint16_t
            // and would drop bits 16 and up (output, input, power).
            else if (strcmp(name, "DRIVER_INTERFACE") == 0) interfaces = value.toUInt();
        }
        emit deviceDriverInfo(deviceName, exec, version, interfaces);
    }
}

void IndiBusClient::newProperty(INDI::Property property)
{
    // Only health data here. deviceConnected is driven by updateProperty()
    // alone, so its behaviour stays the same.
    emitHealth(property);
}

void IndiBusClient::newMessage(INDI::BaseDevice dp, int messageID)
{
    // libindi stores messages as "<timestamp>: <text>", the timestamp being
    // UTC without a zone suffix.
    static const QRegularExpression prefix("^(\\d{4}-\\d{2}-\\d{2}T\\d{2}:\\d{2}:\\d{2}(?:\\.\\d+)?): ");
    QString text = QString::fromStdString(dp.messageQueue(messageID));
    QDateTime time;
    const QRegularExpressionMatch m = prefix.match(text);
    if (m.hasMatch())
    {
        time = QDateTime::fromString(m.captured(1), Qt::ISODateWithMs);
        time.setTimeZone(QTimeZone(QByteArray("UTC")));
        text = text.mid(m.capturedLength());
    }
    if (!time.isValid())
        time = QDateTime::currentDateTimeUtc();
    text = text.trimmed();
    if (text.size() > 200)
        text = text.left(199) + QChar(0x2026);
    emit deviceMessage(QString(dp.getDeviceName()), text, time.toString(Qt::ISODate));
}

void IndiBusClient::updateProperty(INDI::Property property)
{
    emitHealth(property);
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
