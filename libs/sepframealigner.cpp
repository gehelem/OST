#include "sepframealigner.h"
#include <solverprofiles.h>
#include <fitsio.h>
#include <QEventLoop>
#include <QTimer>
#include <QHash>
#include <QPair>
#include <algorithm>
#include <array>
#include <cmath>

using namespace SolverHostProtocol;

namespace
{

// Capped combinatorially (choosing 3 of maxStars) - this is the
// dominant lever, not a detail: comparisons grow as maxStars^6
// (C(n,3) triangles per side, cross-matched against each other). At
// 40 stars that's 9880 triangles/side, 97.6M cross-comparisons - at a
// tolerance of a few percent, random ratio coincidences alone land
// enough "votes" to saturate every one of the 1600 possible star
// pairs (confirmed in testing: correspondences=1600, i.e. all of
// them, on real frames that should barely have anything in common).
// 10 - the number guider's own old SEP matcher used for years - keeps
// it at C(10,3)=120 triangles/side, 14400 comparisons: the same
// coincidence rate then averages under 1 vote per pair, well under
// kMinVotes, letting genuine matches (voted by many real triangles)
// actually stand out.
constexpr int kMaxStars = 10;
constexpr size_t kMinStars = 3;

// A triangle too close to a straight line has unstable ratios - a
// tiny centroid shift swings which side counts as "short"/"mid", or
// the ratios themselves, so the same real triangle can fail to match
// itself between two frames. Reject anything with largest-to-smallest
// angle this skewed (same precaution astroalign takes).
constexpr double kMinShortToLongRatio = 0.15;

// A triangle described by the indices of its three vertices (into
// whichever star list it was built from) and its two shortest-side
// ratios a/c, b/c - invariant to translation, rotation AND uniform
// scale, so a close ratio match between a frame triangle and a
// reference triangle implies the same real triangle, however the
// field has rotated/scaled/shifted between the two frames.
struct Triangle
{
    int shortVertex, midVertex, longVertex;
    double ratioShortToLong;
    double ratioMidToLong;
};

std::vector<Triangle> buildTriangles(const QList<FITSImage::Star> &stars)
{
    std::vector<Triangle> triangles;
    const int n = stars.size();
    triangles.reserve(static_cast<size_t>(n) * n * n / 6);

    for (int i = 0; i < n; ++i)
    {
        for (int j = i + 1; j < n; ++j)
        {
            for (int k = j + 1; k < n; ++k)
            {
                cv::Point2f pi(stars[i].x, stars[i].y);
                cv::Point2f pj(stars[j].x, stars[j].y);
                cv::Point2f pk(stars[k].x, stars[k].y);

                // Side opposite vertex i is (j,k), opposite j is (i,k), opposite k is (i,j).
                std::array<std::pair<double, int>, 3> sides =
                {{
                        {cv::norm(pj - pk), i},
                        {cv::norm(pi - pk), j},
                        {cv::norm(pi - pj), k}
                    }};
                std::sort(sides.begin(), sides.end());

                const double shortSide = sides[0].first;
                const double midSide = sides[1].first;
                const double longSide = sides[2].first;
                if (longSide < 1e-3)
                {
                    continue; // degenerate (near-coincident stars)
                }
                if (shortSide / longSide < kMinShortToLongRatio)
                {
                    continue; // too thin/near-collinear - unstable ratios
                }

                Triangle t;
                t.shortVertex = sides[0].second;
                t.midVertex = sides[1].second;
                t.longVertex = sides[2].second;
                t.ratioShortToLong = shortSide / longSide;
                t.ratioMidToLong = midSide / longSide;
                triangles.push_back(t);
            }
        }
    }
    return triangles;
}

// Both lists are sorted by the same rule (shortest/middle/longest
// opposite side), so matching triangles automatically carry the right
// vertex-to-vertex correspondence - no separate solve needed.
//
// A real (frameVertex, referenceVertex) pair is the shared vertex of
// many different matching triangles - with 40 stars, a true pair can
// be the shortVertex/midVertex/longVertex of up to C(38,2)=703
// triangles, and under a consistent transform every one of them
// should independently clear the ratio test. A coincidental match
// between two unrelated triangles doesn't repeat like that. Counting
// votes per unique pair (Hough-style) and keeping only pairs with
// enough of them turns that difference into a hard filter - without
// it, 40 stars gives C(40,3)=9880 triangles per side, so even a small
// per-pair false-positive rate among the 9880x9880 cross-comparisons
// floods the correspondence list with millions of duplicate pushes of
// the same few hundred real pairs: RANSAC chokes on the volume, and
// the true matches get diluted well below any sane inlier-ratio
// threshold (confirmed in testing: 5M correspondences, 208k genuine
// inliers - 4%, nowhere near the 50% floor).
bool matchTriangles(const QList<FITSImage::Star> &frameStars, const QList<FITSImage::Star> &referenceStars,
                     std::vector<cv::Point2f> &framePoints, std::vector<cv::Point2f> &referencePoints,
                     FrameAlignerDiagnostics &diagnostics)
{
    // Back to the original value - loosening it to 0.03 was a guess
    // that backfired: with only 10 stars, each one is already shared
    // by 36 different triangles (C(9,2)), so even a moderate raw
    // match rate floods most of the >=3-vote threshold through by
    // sheer combinatorial redundancy, not chance alone (confirmed:
    // 93 of the 100 possible pairs cleared it at 0.03). A tighter
    // tolerance cuts the raw match rate directly instead of relying
    // on the vote count to compensate for it.
    constexpr double kTolerance = 0.01;
    // A coincidental ratio match landing in more than 2 independent
    // triangles by chance should be rare even at this star count -
    // matchedTrianglePairs in the diagnostics shows whether that
    // still holds.
    constexpr int kMinVotes = 3;
    // Gilles: once enough pairs have real confidence behind them,
    // there's no point scanning the rest looking for more - stop as
    // soon as this many distinct pairs have cleared kMinVotes.
    constexpr int kTargetConfirmedPairs = 10;

    const std::vector<Triangle> frameTriangles = buildTriangles(frameStars);
    const std::vector<Triangle> referenceTriangles = buildTriangles(referenceStars);
    diagnostics.frameTriangles = int(frameTriangles.size());
    diagnostics.referenceTriangles = int(referenceTriangles.size());

    QHash<QPair<int, int>, int> votes;
    auto vote = [&](int frameVertex, int referenceVertex)
    {
        ++votes[qMakePair(frameVertex, referenceVertex)];
    };
    auto confirmedPairs = [&]()
    {
        int confirmed = 0;
        for (auto it = votes.constBegin(); it != votes.constEnd(); ++it)
        {
            confirmed += it.value() >= kMinVotes ? 1 : 0;
        }
        return confirmed;
    };

    // Stars are already brightness-sorted (detectStars()), so
    // frameTriangles starts with the brightest/most reliable stars -
    // stopping once there's enough confirmed evidence means the
    // triangles actually scanned are also the most trustworthy ones,
    // not an arbitrary subset.
    for (const Triangle &ft : frameTriangles)
    {
        for (const Triangle &rt : referenceTriangles)
        {
            if (std::abs(ft.ratioShortToLong - rt.ratioShortToLong) > kTolerance
                    || std::abs(ft.ratioMidToLong - rt.ratioMidToLong) > kTolerance)
            {
                continue;
            }

            ++diagnostics.matchedTrianglePairs;
            vote(ft.shortVertex, rt.shortVertex);
            vote(ft.midVertex, rt.midVertex);
            vote(ft.longVertex, rt.longVertex);
        }

        if (confirmedPairs() >= kTargetConfirmedPairs)
        {
            break;
        }
    }

    for (auto it = votes.constBegin(); it != votes.constEnd(); ++it)
    {
        if (it.value() < kMinVotes)
        {
            continue;
        }
        framePoints.emplace_back(frameStars[it.key().first].x, frameStars[it.key().first].y);
        referencePoints.emplace_back(referenceStars[it.key().second].x, referenceStars[it.key().second].y);
    }

    // Whatever weak/coincidental pairs survive the vote floor are
    // still handed to estimateAffinePartial2D's own RANSAC, which
    // rejects whatever doesn't agree with the dominant transform.
    return !framePoints.empty();
}

}

SepFrameAligner::SepFrameAligner(QString webroot, QString label)
    : mWebroot(std::move(webroot)), mLabel(std::move(label))
{
}

SolverHostClient *SepFrameAligner::solverClient() const
{
    if (!mSolverClient)
        mSolverClient = std::make_unique<SolverHostClient>(mWebroot, mLabel);
    return mSolverClient.get();
}

QList<FITSImage::Star> SepFrameAligner::detectStars(const cv::Mat &image, int maxStars) const
{
    // Full-resolution buffer, no pre-scaling of our own - same as
    // focus/guider/inspector/sequencer, proven to work on real camera
    // frames already. The Parameters tuning below (initialKeep) is the
    // normal, sanctioned customization path - same mechanism Focus::
    // buildStarDetectionParameters() already uses - not a second-guess
    // of the call itself.
    FITSImage::Statistic stats;
    stats.width = uint16_t(image.cols);
    stats.height = uint16_t(image.rows);
    stats.channels = 1;
    stats.ndim = 2;
    stats.samples_per_channel = uint32_t(image.cols) * uint32_t(image.rows);
    stats.bytesPerPixel = sizeof(float);
    stats.dataType = TFLOAT;

    // initialKeep (default: effectively unlimited) is what
    // StellarSolver's own extraction loop uses to cap how many sources
    // get full per-star processing (HFR, deblending) - unlike keepNum,
    // which only truncates the list afterwards, once that work is
    // already done. We only ever keep maxStars of them anyway; a
    // generous 5x margin leaves room for the odd spurious detection
    // without asking SEP to fully characterize every one of the
    // (possibly hundreds of) fainter sources a real deep frame has.
    Parameters params = builtInSolverProfiles()[0];
    params.initialKeep = maxStars * 5;

    SolverHostClient *client = solverClient();
    QString shmPath = client->writeAnalysisBuffer(image.data, pixelBufferSize(stats));

    QJsonObject req;
    req["cmd"] = "findstars";
    req["imagePath"] = shmPath;
    req["stats"] = statisticToJson(stats);
    req["zones"] = 1;
    req["params"] = parametersToJson(params);

    // send() is async; this nested loop just blocks the calling
    // (align+stack worker) thread until the reply arrives, same idea as
    // any synchronous wrapper over a Qt async API. responded/stars are
    // captured by reference into the callback stored inside client -
    // safe only because the timeout branch below unconditionally
    // releases the client (discarding the callback unfired) before
    // returning, so it can never run after this stack frame is gone.
    QList<FITSImage::Star> stars;
    bool responded = false;
    QEventLoop loop;
    client->send(req, [&stars, &responded, &loop](const QJsonObject &resp)
    {
        if (resp["ok"].toBool())
        {
            for (const auto &v : resp["stars"].toArray())
                stars.append(starFromJson(v.toObject()));
        }
        responded = true;
        loop.quit();
    });

    // Safety net only, same 10s margin the old in-process version used
    // - this child is kept warm across calls (unlike IndiModule's
    // one-shot callers), so the normal case answers in well under a
    // second.
    QTimer timeoutTimer;
    timeoutTimer.setSingleShot(true);
    QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeoutTimer.start(10000);
    loop.exec();

    if (!responded)
    {
        // Wedged - discard the callback unfired and kill the child
        // rather than risk it answering later into a destroyed loop;
        // the next detectStars() call lazily respawns a fresh one.
        client->release();
    }

    std::sort(stars.begin(), stars.end(), [](const FITSImage::Star & a, const FITSImage::Star & b)
    {
        return a.flux > b.flux;
    });
    if (stars.size() > maxStars)
    {
        stars = stars.mid(0, maxStars);
    }
    return stars;
}

void SepFrameAligner::cacheReference(const cv::Mat &reference)
{
    mReferenceStars = detectStars(reference, kMaxStars);
}

bool SepFrameAligner::findCorrespondences(const cv::Mat &frame,
        std::vector<cv::Point2f> &framePoints,
        std::vector<cv::Point2f> &referencePoints,
        FrameAlignerDiagnostics &diagnostics) const
{
    diagnostics.referenceFeatures = mReferenceStars.size();
    if (size_t(mReferenceStars.size()) < kMinStars)
    {
        return false;
    }

    const QList<FITSImage::Star> frameStars = detectStars(frame, kMaxStars);
    diagnostics.frameFeatures = frameStars.size();
    if (size_t(frameStars.size()) < kMinStars)
    {
        return false;
    }

    return matchTriangles(frameStars, mReferenceStars, framePoints, referencePoints, diagnostics);
}
