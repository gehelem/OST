#include "ostguidelog.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>

OSTGuideLog::~OSTGuideLog()
{
    close();
}

bool OSTGuideLog::isOpen() const
{
    return _file.isOpen();
}

QString OSTGuideLog::fileName() const
{
    return _file.fileName();
}

void OSTGuideLog::open(const QString &webroot, const QString &baseName)
{
    if (_file.isOpen())
        _file.close();

    // webroot may be a per-module subfolder that doesn't exist yet.
    QDir().mkpath(webroot);

    const QString fname = webroot + "/" + baseName + "_" +
                           QDateTime::currentDateTime().toString("yyyy-MM-dd_HHmmss") + ".jsonl";
    _file.setFileName(fname);
    if (!_file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return;
    _t0Ms = QDateTime::currentDateTime().toMSecsSinceEpoch();
}

void OSTGuideLog::write(const QString &type, const QJsonObject &fields)
{
    if (!_file.isOpen())
        return;

    const QDateTime now = QDateTime::currentDateTime();
    QJsonObject o = fields;
    o["type"] = type;
    o["t"] = (now.toMSecsSinceEpoch() - _t0Ms) / 1000.0;
    o["clock"] = now.toString("HH:mm:ss.zzz");   // wall-clock time, for findings - easier to place than elapsed seconds

    _file.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    _file.write("\n");
    _file.flush();
}

void OSTGuideLog::close()
{
    if (!_file.isOpen())
        return;
    _file.close();
}
