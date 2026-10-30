#pragma once

#include <QString>
#include <QStringList>

// Reads back an OSTGuideLog session file (see libs/ostguidelog.h) and
// reports a short list of plain-language findings about common guiding
// problems: DEC integral windup, backlash kick effectiveness, calibration
// quality. Companion to PHD2LogAnalyzer, which covers the numeric RMS/peak/
// drift stats PHD Log Viewer also computes from the PHD2-format log; this
// one needs the richer per-frame internal state only the OST log carries.
class OSTGuideLogAdvisor
{
public:
    // One line per finding, ready to logInfo/logWarning. Empty if the file
    // couldn't be read or nothing was worth flagging.
    static QStringList Advise(const QString &logFilePath);
};
