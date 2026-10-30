#include "ostguidelogadvisor.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QVector>
#include <cmath>

namespace
{

struct CalPulse
{
    bool   isKick = false;
    double dx = 0, dy = 0;
};

}

QStringList OSTGuideLogAdvisor::Advise(const QString &logFilePath)
{
    QStringList findings;

    QFile f(logFilePath);
    if (logFilePath.isEmpty() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
        return findings;

    // DEC integral windup: a run of consecutive guide_frame rows where
    // |intDE| only grows is the signature of the PI integral accumulating
    // while mechanical backlash absorbs pulses on a direction reversal. (The
    // live anti-windup freeze in SMComputeGuide only covers the one frame
    // right after a kick - a run spanning several frames means backlash is
    // taking longer than that to clear.) intDE is forced to 0 every frame
    // while the Hysteresis algorithm is selected, so this naturally finds
    // nothing during a Hysteresis session.
    double prevAbsIntDE = 0, runStartT = 0, runPeak = 0;
    double bestRunStartT = 0, bestRunPeak = 0;
    int    runLen = 0, bestRunLen = 0;

    // Per-state (2=North, 3=South) calibration pulses, in order, to judge
    // whether the backlash kick before that pass fully took up the slack.
    QMap<int, QVector<CalPulse>> calPulses;

    int    calRetries = 0;
    double calDriftRatio = -1;

    while (!f.atEnd())
    {
        const QByteArray line = f.readLine();
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QString type = o["type"].toString();

        if (type == "guide_frame")
        {
            const double t = o["t"].toDouble();
            const double absIntDE = std::fabs(o["intDE"].toDouble());
            if (absIntDE > 0.3 && absIntDE >= prevAbsIntDE)
            {
                if (runLen == 0) runStartT = t;
                runLen++;
                runPeak = qMax(runPeak, absIntDE);
            }
            else
            {
                if (runLen > bestRunLen)
                {
                    bestRunLen = runLen;
                    bestRunStartT = runStartT;
                    bestRunPeak = runPeak;
                }
                runLen = 0;
                runPeak = 0;
            }
            prevAbsIntDE = absIntDE;
        }
        else if (type == "cal_pulse")
        {
            const int state = o["state"].toInt();
            if (state == 2 || state == 3)
            {
                CalPulse p;
                p.isKick = o["isKick"].toBool();
                p.dx = o["dx"].toDouble();
                p.dy = o["dy"].toDouble();
                calPulses[state].append(p);
            }
        }
        else if (type == "cal_quality_reject")
        {
            calRetries++;
        }
        else if (type == "cal_result")
        {
            calDriftRatio = o["driftRatio"].toDouble();
        }
    }
    if (runLen > bestRunLen)
    {
        bestRunLen = runLen;
        bestRunStartT = runStartT;
        bestRunPeak = runPeak;
    }

    if (bestRunLen >= 5)
    {
        findings << QString("DEC integral grew for %1 consecutive frames (starting at t=%2s), peaking at %3px before a correction fired - classic backlash windup; consider the Hysteresis DEC algorithm (decguidealgo) or a larger backlash kick.")
                 .arg(bestRunLen).arg(bestRunStartT, 0, 'f', 1).arg(bestRunPeak, 0, 'f', 2);
    }

    for (int state : {2, 3})
    {
        QVector<double> mags;
        for (const CalPulse &p : calPulses.value(state))
            if (!p.isKick)
                mags.append(std::sqrt(p.dx * p.dx + p.dy * p.dy));

        if (mags.size() >= 3)
        {
            const double firstMag = mags.first();
            double restSum = 0;
            for (int i = 1; i < mags.size(); i++) restSum += mags[i];
            const double restMag = restSum / (mags.size() - 1);
            if (restMag > 1e-6 && firstMag < 0.7 * restMag)
            {
                findings << QString("The backlash kick before the %1 calibration pass left the first measurement undersized (%2px vs %3px average for the rest of the pass) - the kick may not fully take up the mechanical backlash; consider increasing decbacklashkick.")
                         .arg(state == 2 ? "North" : "South")
                         .arg(firstMag, 0, 'f', 2).arg(restMag, 0, 'f', 2);
            }
        }
    }

    if (calRetries > 0)
        findings << QString("Calibration needed %1 retr%2 for excessive background drift before succeeding - polar alignment may be marginal.")
                 .arg(calRetries).arg(calRetries == 1 ? "y" : "ies");

    if (calDriftRatio > 0.3)
        findings << QString("Calibration's background drift ratio is %1 - a significant fraction of the measured rate is tracking/polar-alignment drift rather than the pulse itself.")
                 .arg(calDriftRatio, 0, 'f', 2);

    return findings;
}
