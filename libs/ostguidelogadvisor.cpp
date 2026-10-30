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

// Average of the first and last third of a sequence - a cheap way to spot a
// level shift over a session without a full linear regression. Used both
// for the SNR trend and the over/under-correction bias checks below.
void firstLastThirdAvg(const QVector<double> &v, double &firstAvg, double &lastAvg)
{
    firstAvg = lastAvg = 0;
    const int third = v.size() / 3;
    if (third == 0) return;
    for (int i = 0; i < third; i++) firstAvg += v[i];
    for (int i = v.size() - third; i < v.size(); i++) lastAvg += v[i];
    firstAvg /= third;
    lastAvg /= third;
}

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
    bool   decHysteresisActive = false;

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

    // Over/under-correction: raRawDistance/decRawDistance is each frame's
    // measured drift, i.e. whatever the previous pulse left behind - its
    // own sign-flip rate and level over the session are exactly the usual
    // control-loop tuning signals (oscillation vs sluggish response).
    QVector<double> raRaws, decRaws;
    double prevRaRaw = 0, prevDecRaw = 0;
    bool   havePrevRaRaw = false, havePrevDecRaw = false;
    int    raFlips = 0, raTransitions = 0, decFlips = 0, decTransitions = 0;
    double sumAbsRaRaw = 0, sumAbsDecRaw = 0;

    while (!f.atEnd())
    {
        const QByteArray line = f.readLine();
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QString type = o["type"].toString();

        if (type == "session_start")
        {
            const QJsonObject params = o["params"].toObject();
            pulsemaxCap        = params["guideParams"].toObject()["pulsemax"].toDouble(-1);
            backlashMaxCap     = params["backlash"].toObject()["max"].toDouble(-1);
            decHysteresisActive = params["decguidealgo"].toObject()["hysteresis"].toBool(false);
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

            const double raRaw = o["raRawDistance"].toDouble();
            const double decRaw = o["decRawDistance"].toDouble();
            raRaws.append(raRaw);
            decRaws.append(decRaw);
            sumAbsRaRaw += std::fabs(raRaw);
            sumAbsDecRaw += std::fabs(decRaw);
            // Ignore near-zero values on either side of a transition - their
            // sign is noise, not a meaningful flip.
            if (havePrevRaRaw && std::fabs(raRaw) > 0.05 && std::fabs(prevRaRaw) > 0.05)
            {
                raTransitions++;
                if ((raRaw > 0) != (prevRaRaw > 0)) raFlips++;
            }
            prevRaRaw = raRaw;
            havePrevRaRaw = true;
            if (havePrevDecRaw && std::fabs(decRaw) > 0.05 && std::fabs(prevDecRaw) > 0.05)
            {
                decTransitions++;
                if ((decRaw > 0) != (prevDecRaw > 0)) decFlips++;
            }
            prevDecRaw = decRaw;
            havePrevDecRaw = true;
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
        double firstAvg, lastAvg;
        firstLastThirdAvg(snrs, firstAvg, lastAvg);
        if (firstAvg > 1.0 && lastAvg < 0.5 * firstAvg)
            findings << QString("Guide star SNR dropped from %1 to %2 over the session - check for clouds, dew, or focus drift.")
                     .arg(firstAvg, 0, 'f', 1).arg(lastAvg, 0, 'f', 1);
    }

    // Overcorrection: the raw residual flips sign on most frames with a
    // non-trivial amplitude - a square-wave-like oscillation typical of too
    // high a gain, as opposed to the gentle, mostly-random sign flips normal
    // seeing noise produces around a well-centered residual.
    if (raTransitions >= 20 && (double)raFlips / raTransitions > 0.65 && sumAbsRaRaw / raRaws.size() > 1.0)
        findings << QString("RA raw residual flips sign on %1% of consecutive frames with a %2px average swing - looks like overcorrection; consider lowering raAgr or raintgain.")
                 .arg(100.0 * raFlips / raTransitions, 0, 'f', 0).arg(sumAbsRaRaw / raRaws.size(), 0, 'f', 2);

    if (decTransitions >= 20 && (double)decFlips / decTransitions > 0.65 && sumAbsDecRaw / decRaws.size() > 1.0)
        findings << QString("DEC raw residual flips sign on %1% of consecutive frames with a %2px average swing - looks like overcorrection; consider lowering %3.")
                 .arg(100.0 * decFlips / decTransitions, 0, 'f', 0).arg(sumAbsDecRaw / decRaws.size(), 0, 'f', 2)
                 .arg(decHysteresisActive ? "the Hysteresis factor (decguidealgo)" : "deAgr or deintgain");

    // Undercorrection: the raw residual sits on the same side of zero for
    // both the start and the end of the session instead of centering on it -
    // a persistent bias the gain isn't nulling, as opposed to drift/windup
    // which grow rather than hold steady.
    if (raRaws.size() >= 30)
    {
        double firstAvg, lastAvg;
        firstLastThirdAvg(raRaws, firstAvg, lastAvg);
        if (std::fabs(firstAvg) > 1.0 && std::fabs(lastAvg) > 1.0 && firstAvg * lastAvg > 0)
            findings << QString("RA raw residual keeps a persistent ~%1px bias throughout the session instead of centering on zero - gain may be too low to null it; consider raising raAgr or raintgain.")
                     .arg((std::fabs(firstAvg) + std::fabs(lastAvg)) / 2.0, 0, 'f', 2);
    }
    if (decRaws.size() >= 30)
    {
        double firstAvg, lastAvg;
        firstLastThirdAvg(decRaws, firstAvg, lastAvg);
        if (std::fabs(firstAvg) > 1.0 && std::fabs(lastAvg) > 1.0 && firstAvg * lastAvg > 0)
            findings << QString("DEC raw residual keeps a persistent ~%1px bias throughout the session instead of centering on zero - gain may be too low to null it; consider raising %2.")
                     .arg((std::fabs(firstAvg) + std::fabs(lastAvg)) / 2.0, 0, 'f', 2)
                     .arg(decHysteresisActive ? "the Hysteresis factor (decguidealgo)" : "deAgr or deintgain");
    }

    return findings;
}
