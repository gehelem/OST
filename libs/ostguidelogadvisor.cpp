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

    // Thresholds read from the one session_start record (always first).
    double pulsemaxCap = -1, backlashMaxCap = -1;

    // DEC direction reversals: each one re-crosses the mechanical backlash
    // dead zone, so a high rate is itself worth flagging regardless of
    // windup, independently of whichever DEC algorithm is in use.
    QString lastDecDir;
    int     decReversals = 0;
    double  firstGuideT = -1, lastGuideT = -1;

    // Pulse saturation and backlash-ceiling tracking.
    int    guideFrameCount = 0, raSatCount = 0, decSatCount = 0;
    bool   backlashHitCeiling = false;
    QVector<double> snrs;

    while (!f.atEnd())
    {
        const QByteArray line = f.readLine();
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QString type = o["type"].toString();

        if (type == "session_start")
        {
            const QJsonObject params = o["params"].toObject();
            pulsemaxCap    = params["guideParams"].toObject()["pulsemax"].toDouble(-1);
            backlashMaxCap = params["backlash"].toObject()["max"].toDouble(-1);
        }
        else if (type == "guide_frame")
        {
            const double t = o["t"].toDouble();
            if (firstGuideT < 0) firstGuideT = t;
            lastGuideT = t;
            guideFrameCount++;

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

            const QString decDir = o["decDirection"].toString();
            if (!decDir.isEmpty())
            {
                if (!lastDecDir.isEmpty() && decDir != lastDecDir)
                    decReversals++;
                lastDecDir = decDir;
            }

            if (pulsemaxCap > 0)
            {
                const double raMs = o["raDurationMs"].toDouble();
                const double decMs = o["decDurationMs"].toDouble();
                if (raMs >= pulsemaxCap) raSatCount++;
                if (decMs >= pulsemaxCap) decSatCount++;
            }
            if (backlashMaxCap > 0 && o["decBacklashCompensationMs"].toDouble() >= 0.95 * backlashMaxCap)
                backlashHitCeiling = true;

            snrs.append(o["snr"].toDouble());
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

    const double durationMin = (lastGuideT > firstGuideT) ? (lastGuideT - firstGuideT) / 60.0 : 0;
    if (durationMin > 0.5 && decReversals / durationMin > 2.0)
    {
        findings << QString("DEC reversed direction %1 times over %2 min (~%3/min) - each reversal re-crosses the mechanical backlash dead zone; consider single-direction DEC guiding (disCorrections) or a deliberate declination drift to avoid reversing at all.")
                 .arg(decReversals).arg(durationMin, 0, 'f', 1).arg(decReversals / durationMin, 0, 'f', 1);
    }

    if (guideFrameCount > 0 && pulsemaxCap > 0)
    {
        if ((double)raSatCount / guideFrameCount > 0.2)
            findings << QString("RA pulse hit its max duration on %1% of frames - periodic error or drift may exceed what the current pulsemax/raAgr can correct.")
                     .arg(100.0 * raSatCount / guideFrameCount, 0, 'f', 0);
        if ((double)decSatCount / guideFrameCount > 0.2)
            findings << QString("DEC pulse hit its max duration on %1% of frames - deAgr may be too low, or the mount can't keep up with the current drift/backlash.")
                     .arg(100.0 * decSatCount / guideFrameCount, 0, 'f', 0);
    }

    if (backlashHitCeiling)
        findings << QString("DEC backlash compensation reached its configured maximum (%1ms) at some point - the real backlash may be larger than that ceiling allows; consider raising it.")
                 .arg(backlashMaxCap, 0, 'f', 0);

    if (snrs.size() >= 30)
    {
        const int third = snrs.size() / 3;
        double firstAvg = 0, lastAvg = 0;
        for (int i = 0; i < third; i++) firstAvg += snrs[i];
        for (int i = snrs.size() - third; i < snrs.size(); i++) lastAvg += snrs[i];
        firstAvg /= third;
        lastAvg /= third;
        if (firstAvg > 1.0 && lastAvg < 0.5 * firstAvg)
            findings << QString("Guide star SNR dropped from %1 to %2 over the session - check for clouds, dew, or focus drift.")
                     .arg(firstAvg, 0, 'f', 1).arg(lastAvg, 0, 'f', 1);
    }

    return findings;
}
