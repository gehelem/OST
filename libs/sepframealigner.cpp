#include "sepframealigner.h"
#include <fitsio.h>
#include <QEventLoop>
#include <QTimer>
#include <algorithm>
#include <array>
#include <cmath>

namespace
{

// Capped combinatorially (choosing 3 of maxStars) - 20 keeps the
// O(n^3) triangle build and the O(n^3 x m^3) cross-match both well
// under a second even on modest hardware, same spirit as guider's own
// keepBrightest() cap (there 30, for an O(n^2) voting search instead).
constexpr int kMaxStars = 20;
constexpr size_t kMinStars = 3;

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
bool matchTriangles(const QList<FITSImage::Star> &frameStars, const QList<FITSImage::Star> &referenceStars,
                     std::vector<cv::Point2f> &framePoints, std::vector<cv::Point2f> &referencePoints)
{
    constexpr double kTolerance = 0.01;

    const std::vector<Triangle> frameTriangles = buildTriangles(frameStars);
    const std::vector<Triangle> referenceTriangles = buildTriangles(referenceStars);

    auto pushVertex = [&](int frameVertex, int referenceVertex)
    {
        framePoints.emplace_back(frameStars[frameVertex].x, frameStars[frameVertex].y);
        referencePoints.emplace_back(referenceStars[referenceVertex].x, referenceStars[referenceVertex].y);
    };

    for (const Triangle &ft : frameTriangles)
    {
        for (const Triangle &rt : referenceTriangles)
        {
            if (std::abs(ft.ratioShortToLong - rt.ratioShortToLong) > kTolerance
                    || std::abs(ft.ratioMidToLong - rt.ratioMidToLong) > kTolerance)
            {
                continue;
            }

            pushVertex(ft.shortVertex, rt.shortVertex);
            pushVertex(ft.midVertex, rt.midVertex);
            pushVertex(ft.longVertex, rt.longVertex);
        }
    }

    // Duplicate and occasionally wrong correspondences (two unrelated
    // triangles coincidentally sharing near-identical ratios) are
    // expected here - FrameAligner::align() hands all of this to
    // estimateAffinePartial2D's own RANSAC, which rejects whatever
    // doesn't agree with the dominant transform.
    return !framePoints.empty();
}

}

QList<FITSImage::Star> SepFrameAligner::detectStars(const cv::Mat &image, int maxStars) const
{
    FITSImage::Statistic stats;
    stats.width = uint16_t(image.cols);
    stats.height = uint16_t(image.rows);
    stats.channels = 1;
    stats.ndim = 2;
    stats.samples_per_channel = uint32_t(image.cols) * uint32_t(image.rows);
    stats.bytesPerPixel = sizeof(float);
    stats.dataType = TFLOAT;

    Solver solver;
    solver.ResetSolver(stats, image.data);

    // FindStars() is async; this nested loop just blocks the calling
    // (align+stack worker) thread until the signal fires, same idea as
    // any synchronous wrapper over a Qt async API. The timeout is a
    // safety net only - ssReadySEP() fires successSEP unconditionally,
    // even with zero stars found, so this shouldn't normally trigger.
    QEventLoop loop;
    QObject::connect(&solver, &Solver::successSEP, &loop, &QEventLoop::quit);
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    solver.FindStars(solver.stellarSolverProfiles[0]);
    loop.exec();

    QList<FITSImage::Star> stars = solver.stars;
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
        std::vector<cv::Point2f> &referencePoints) const
{
    if (size_t(mReferenceStars.size()) < kMinStars)
    {
        return false;
    }

    const QList<FITSImage::Star> frameStars = detectStars(frame, kMaxStars);
    if (size_t(frameStars.size()) < kMinStars)
    {
        return false;
    }

    return matchTriangles(frameStars, mReferenceStars, framePoints, referencePoints);
}
