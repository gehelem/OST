#ifndef SOLVERHOSTPROTOCOL_h_
#define SOLVERHOSTPROTOCOL_h_
// Wire protocol between IndiModule (parent) and its own solverhost child
// process (one per module instance, spawned and killed on demand - see
// IndiModule::ensureSolverProcess()/releaseSolver() in indimodule.cpp).
// One JSON object per line, both directions, over the QProcess's own
// stdin/stdout pipes. The image buffer itself never goes through this
// channel - the parent writes it to a file under /dev/shm (tmpfs,
// RAM-backed) and only the path travels in the command.
//
// Reuses StellarSolver's own structs (FITSImage::Statistic/Star/Solution,
// SSolver::Parameters) as the API's logical contract instead of inventing
// new DTOs - Parameters in particular serializes through its own
// convertToMap()/convertFromMap() (exported by libstellarsolver6.so)
// instead of a hand-written field list.
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <stellarsolver.h>

namespace SolverHostProtocol
{

// Single source of truth for the per-command safety nets solverhost.cpp
// runs internally AND the margin IndiModule's own parent-side watchdog
// (mSolverTimeoutTimer) waits beyond them - previously two separate
// hard-coded numbers tied together only by a comment, so raising one
// without the other would make the parent start killing jobs the child
// itself considers still healthy.
constexpr int kFindStarsTimeoutMs = 20000;
constexpr int kSolveFieldTimeoutMs = 30000;
// The parent never knows which command is in flight by the time its
// watchdog fires, so it uses one value - the longer of the two, plus a
// margin to actually stay a last resort rather than racing the child's
// own net.
constexpr int kParentSolverTimeoutMs =
    (kFindStarsTimeoutMs > kSolveFieldTimeoutMs ? kFindStarsTimeoutMs : kSolveFieldTimeoutMs) + 5000;

// Bumped whenever the request/response JSON shape changes in a way a
// peer built against an older version of this header would not parse
// the way this one expects. solverhost.cpp announces its own value in
// a one-line hello right after spawning (see main()); the parent
// checks it in IndiModule::onSolverProcessOutput() before trusting
// anything else the child says, so a stale binary left behind by a
// partial upgrade is refused with a clear error instead of exchanging
// JSON both sides parse but interpret differently.
constexpr int kProtocolVersion = 1;

inline QJsonObject statisticToJson(const FITSImage::Statistic &s)
{
    QJsonObject o;
    o["width"] = s.width;
    o["height"] = s.height;
    o["channels"] = s.channels;
    o["dataType"] = static_cast<int>(s.dataType);
    o["bytesPerPixel"] = s.bytesPerPixel;
    o["samples_per_channel"] = static_cast<qint64>(s.samples_per_channel);
    o["size"] = static_cast<qint64>(s.size);
    QJsonArray mn, mx, me, sd;
    for (int i = 0; i < 3; i++)
    {
        mn.append(s.min[i]);
        mx.append(s.max[i]);
        me.append(s.mean[i]);
        sd.append(s.stddev[i]);
    }
    o["min"] = mn;
    o["max"] = mx;
    o["mean"] = me;
    o["stddev"] = sd;
    return o;
}

inline FITSImage::Statistic statisticFromJson(const QJsonObject &o)
{
    FITSImage::Statistic s;
    s.width = static_cast<uint16_t>(o["width"].toInt());
    s.height = static_cast<uint16_t>(o["height"].toInt());
    s.channels = static_cast<uint8_t>(o["channels"].toInt());
    s.dataType = static_cast<uint32_t>(o["dataType"].toInt());
    s.bytesPerPixel = o["bytesPerPixel"].toInt();
    s.samples_per_channel = static_cast<uint32_t>(o["samples_per_channel"].toVariant().toLongLong());
    s.size = o["size"].toVariant().toLongLong();
    QJsonArray mn = o["min"].toArray(), mx = o["max"].toArray(), me = o["mean"].toArray(), sd = o["stddev"].toArray();
    for (int i = 0; i < 3; i++)
    {
        s.min[i] = mn[i].toDouble();
        s.max[i] = mx[i].toDouble();
        s.mean[i] = me[i].toDouble();
        s.stddev[i] = sd[i].toDouble();
    }
    return s;
}

// Statistic::size is the original BLOB/file's own byte count (FITS header
// included for a live capture, see fileio.cpp's loadBlob()) - NOT the
// decoded pixel buffer's length. Use this instead wherever a raw byte
// count for the pixel buffer itself is needed (writing/reading the
// /dev/shm transfer file) - confirmed live: using stats.size there writes
// a truncated-or-overrun buffer that a plate solve is sensitive enough to
// fail on, even though a star extraction can shrug it off.
inline qint64 pixelBufferSize(const FITSImage::Statistic &s)
{
    return static_cast<qint64>(s.samples_per_channel) * s.channels * s.bytesPerPixel;
}

inline QJsonObject parametersToJson(const SSolver::Parameters &p)
{
    return QJsonObject::fromVariantMap(SSolver::Parameters::convertToMap(p));
}

inline SSolver::Parameters parametersFromJson(const QJsonObject &o)
{
    return SSolver::Parameters::convertFromMap(o.toVariantMap());
}

inline QJsonObject starToJson(const FITSImage::Star &s)
{
    QJsonObject o;
    o["x"] = s.x;
    o["y"] = s.y;
    o["mag"] = s.mag;
    o["flux"] = s.flux;
    o["peak"] = s.peak;
    o["HFR"] = s.HFR;
    o["a"] = s.a;
    o["b"] = s.b;
    o["theta"] = s.theta;
    o["ra"] = s.ra;
    o["dec"] = s.dec;
    o["numPixels"] = s.numPixels;
    return o;
}

inline FITSImage::Star starFromJson(const QJsonObject &o)
{
    FITSImage::Star s;
    s.x = o["x"].toDouble();
    s.y = o["y"].toDouble();
    s.mag = o["mag"].toDouble();
    s.flux = o["flux"].toDouble();
    s.peak = o["peak"].toInt();
    s.HFR = o["HFR"].toDouble();
    s.a = o["a"].toDouble();
    s.b = o["b"].toDouble();
    s.theta = o["theta"].toDouble();
    s.ra = o["ra"].toDouble();
    s.dec = o["dec"].toDouble();
    s.numPixels = o["numPixels"].toInt();
    return s;
}

inline QJsonObject solutionToJson(const FITSImage::Solution &s)
{
    QJsonObject o;
    o["fieldWidth"] = s.fieldWidth;
    o["fieldHeight"] = s.fieldHeight;
    o["ra"] = s.ra;
    o["dec"] = s.dec;
    o["orientation"] = s.orientation;
    o["pixscale"] = s.pixscale;
    // Issue #296 - was missing entirely, leaving every solve() across this
    // IPC boundary with an indeterminate parity (FITSImage::Solution has
    // no member initializer of its own) on the receiving side.
    o["parity"] = static_cast<int>(s.parity);
    o["raError"] = s.raError;
    o["decError"] = s.decError;
    return o;
}

inline FITSImage::Solution solutionFromJson(const QJsonObject &o)
{
    FITSImage::Solution s;
    s.fieldWidth = o["fieldWidth"].toDouble();
    s.fieldHeight = o["fieldHeight"].toDouble();
    s.ra = o["ra"].toDouble();
    s.dec = o["dec"].toDouble();
    s.orientation = o["orientation"].toDouble();
    s.pixscale = o["pixscale"].toDouble();
    s.parity = static_cast<FITSImage::Parity>(o["parity"].toInt());
    s.raError = o["raError"].toDouble();
    s.decError = o["decError"].toDouble();
    return s;
}

inline QJsonArray floatListToJson(const QList<float> &l)
{
    QJsonArray a;
    for (float v : l)
        a.append(v);
    return a;
}

inline QList<float> floatListFromJson(const QJsonArray &a)
{
    QList<float> l;
    for (const auto &v : a)
        l.append(v.toDouble());
    return l;
}

// ---- Request shape (parent -> child, one line of JSON) ----
//
// {"cmd": "findstars", "imagePath": "/dev/shm/...", "stats": {...},
//  "zones": 3, "params": {...convertToMap() output...}}
//
// {"cmd": "solvefield", "imagePath": "...", "stats": {...}, "params": {...},
//  "indexFolders": ["/usr/share/astrometry/"],
//  "useScale": true, "scaleLow": 1.0, "scaleHigh": 2.0,
//  "searchRaDeg": 10.5, "searchDecDeg": 45.0}
//
// {"cmd": "quit"}   // graceful shutdown, child exits 0
//
// ---- Response shape (child -> parent, one line of JSON) ----
//
// findstars: {"ok": true, "stars": [...], "hfrAvg": 2.1, "hfrAvgDev": 0.3,
//             "hfrZones": 3, "hfrAvgZone": [...], "hfrAvgDevZone": [...],
//             "thetaAvgZone": [...], "thetaDevAvgZone": [...],
//             "aAxeAvgZone": [...], "bAxeAvgZone": [...], "eAxeAvgZone": [...]}
// solvefield success: {"ok": true, "solution": {...}}
// solvefield/findstars failure: {"ok": false, "error": "..."}
//
// Backend selection (findstars/solvefield alike): StellarSolver already
// natively supports ASTAP/Watney as external backends (SSolver::SolverType
// + ExternalProgramPaths, set via stellarSolver.setProperty(...)) - no
// custom dispatch needed for those. Only a genuinely non-astrometry.net
// engine (e.g. Tetra3) would need its own branch inside solverhost's own
// runFindStars()/runSolveField() later; this external protocol would not
// need to change for that.

} // namespace SolverHostProtocol
#endif
