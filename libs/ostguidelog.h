#pragma once

#include <QFile>
#include <QJsonObject>
#include <QString>

// OST-native companion to PHD2GuideLog (see phd2guidelog.h): a richer,
// optional session log, JSON Lines format (one self-describing JSON object
// per line), written next to the PHD2-format log in the webroot.
//
// Unlike PHD2GuideLog's single static header, this one can record anything
// that happens during a session: the full parameter set at open, a
// timestamped entry whenever a parameter changes mid-session, detailed
// per-pulse calibration data, and per-frame guiding rows with whatever
// extra internal state is worth keeping for after-the-fact analysis.
//
// Deliberately generic: the caller decides the event "type" and its fields,
// this class only owns the file lifecycle and the elapsed-time bookkeeping.
class OSTGuideLog
{
public:
    ~OSTGuideLog();

    // webroot/<baseName>_<timestamp>.jsonl
    void open(const QString &webroot, const QString &baseName);
    void write(const QString &type, const QJsonObject &fields);
    void close();
    bool isOpen() const;
    QString fileName() const;

private:
    QFile  _file;
    qint64 _t0Ms = 0;
};
