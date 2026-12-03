#include "ingestworker.h"
#include "ingestitem.h"
#include "stackerframe.h"
#include <fileio.h>
#include <opencv2/imgproc.hpp>
#include <QFileInfo>
#include <QThread>

namespace
{

// A capture tool writing a frame into the watched folder makes it
// appear in the directory listing (and so in our queue) before all
// its bytes have landed - reading it right away would see a
// truncated/invalid file. Wait for its size to stop growing first,
// same guard ALS's own FileReader relies on. BLOB input doesn't need
// this: newBLOB() only pushes a path once it has finished writing the
// FITS file itself.
bool waitUntilFileIsStable(const QString &path)
{
    const int pollMs = 100;
    const int maxWaitMs = 10000;

    qint64 lastSize = -1;
    int waited = 0;
    while (waited < maxWaitMs)
    {
        qint64 size = QFileInfo(path).size();
        if (size > 0 && size == lastSize)
        {
            return true;
        }
        lastSize = size;
        QThread::msleep(pollMs);
        waited += pollMs;
    }
    return false;
}

int cvTypeFor(uint32_t dataType, QString &error)
{
    switch (dataType)
    {
        case TBYTE:
            return CV_8U;
        case TUSHORT:
            return CV_16U;
        case TFLOAT:
            return CV_32F;
        case TDOUBLE:
            return CV_64F;
        default:
            error = QString("unsupported FITS data type (%1)").arg(dataType);
            return -1;
    }
}

// A view (not a copy) over fileio's own raw single-channel buffer, in
// its native on-disk type - modifying it in place modifies image's
// own internal buffer directly, which debayer() subsequently reads.
bool rawMonoView(fileio &image, cv::Mat &outView, QString &error)
{
    FITSImage::Statistic stats = image.getStats();
    if (stats.channels != 1)
    {
        error = QString("expected a single-channel raw buffer (channels=%1)").arg(stats.channels);
        return false;
    }
    int cvType = cvTypeFor(stats.dataType, error);
    if (cvType < 0)
    {
        return false;
    }
    outView = cv::Mat(stats.height, stats.width, cvType, image.getImageBuffer());
    return true;
}

// After fileio::debayer(), the buffer holds three contiguous planes
// (R, then G, then B - FITS's own NAXIS3 convention, the same one
// saveAsFITS()/fits_create_img() write stacks out in - not cv::Mat's
// interleaved layout). Wrap each plane as its own single-channel Mat
// and merge into one interleaved CV_32FC3 frame, OpenCV's normal
// convention, for the rest of this pipeline (accumulation, alignment,
// warpAffine all expect/produce interleaved multi-channel Mats).
// SaveWorker converts back to planar at the one place it actually
// matters - writing the FITS back out.
bool debayeredToLinearFloatMat(fileio &image, cv::Mat &outMat, QString &error)
{
    FITSImage::Statistic stats = image.getStats();
    if (stats.channels != 3)
    {
        error = QString("expected a debayered 3-channel buffer (channels=%1)").arg(stats.channels);
        return false;
    }
    int cvType = cvTypeFor(stats.dataType, error);
    if (cvType < 0)
    {
        return false;
    }

    const size_t planeBytes = size_t(stats.width) * size_t(stats.height) * size_t(stats.bytesPerPixel);
    uint8_t *buffer = image.getImageBuffer();
    cv::Mat rPlane(stats.height, stats.width, cvType, buffer);
    cv::Mat gPlane(stats.height, stats.width, cvType, buffer + planeBytes);
    cv::Mat bPlane(stats.height, stats.width, cvType, buffer + planeBytes * 2);

    cv::Mat rF, gF, bF;
    rPlane.convertTo(rF, CV_32F);
    gPlane.convertTo(gF, CV_32F);
    bPlane.convertTo(bF, CV_32F);

    std::vector<cv::Mat> planes = { rF, gF, bF };
    cv::merge(planes, outMat);
    return true;
}

// ALS's HotPixelRemover, ported: a pixel more than kHotPixelRatio
// times its 8-neighbor mean is replaced by that mean. Only valid on
// un-debayered data (mono or still-bayered), called before debayer()
// here - same reasoning ALS's own processing.py documents for skipping
// it outright on already-color images: debayering spreads each sensel
// across neighbours, so a real star's peak pixel would trip this just
// as easily as a genuine hot pixel once the data is no longer a raw
// per-sensel reading.
constexpr float kHotPixelRatio = 2.0f;

void removeHotPixels(cv::Mat &mono)
{
    cv::Mat kernel = cv::Mat_<float>({3, 3}, {1, 1, 1, 1, 0, 1, 1, 1, 1}) / 8.0f;
    cv::Mat means;
    cv::filter2D(mono, means, CV_32F, kernel, cv::Point(-1, -1), 0, cv::BORDER_CONSTANT);

    cv::Mat ratio;
    cv::divide(mono, means, ratio);
    cv::Mat hot = ratio > kHotPixelRatio;
    means.copyTo(mono, hot);
}

// ALS's RemoveDark, ported: subtract a master dark, clamped to zero
// rather than left to go negative.
bool subtractDark(cv::Mat &mono, const cv::Mat &dark, QString &error)
{
    if (mono.size() != dark.size())
    {
        error = QString("master dark size %1x%2 doesn't match frame size %3x%4")
                .arg(dark.cols).arg(dark.rows).arg(mono.cols).arg(mono.rows);
        return false;
    }
    cv::Mat diff = mono - dark;
    cv::max(diff, 0.0f, mono);
    return true;
}

}

void IngestWorker::setPreprocessConfig(bool hotPixelRemoval, bool useMasterDark, const QString &masterDarkPath)
{
    QMutexLocker locker(&mConfigMutex);
    mHotPixelRemovalEnabled = hotPixelRemoval;
    mUseMasterDark = useMasterDark;
    mMasterDarkPath = masterDarkPath;
}

bool IngestWorker::ensureMasterDarkLoaded(const QString &path, QString &error)
{
    if (path.isEmpty())
    {
        error = "no master dark path configured";
        return false;
    }
    if (path == mMasterDarkLoadedPath && !mMasterDark.empty())
    {
        return true;
    }

    fileio darkFile;
    if (!darkFile.loadImageBufferOnly(path))
    {
        error = QString("could not read master dark: %1").arg(path);
        return false;
    }
    cv::Mat darkRaw;
    if (!rawMonoView(darkFile, darkRaw, error))
    {
        return false;
    }
    darkRaw.convertTo(mMasterDark, CV_32F);
    mMasterDarkLoadedPath = path;
    return true;
}

QVariant IngestWorker::process(const QVariant &item)
{
    IngestItem ingestItem = item.value<IngestItem>();
    QString path = ingestItem.path;

    if (!waitUntilFileIsStable(path))
    {
        emit conversionFailed(path, "file never stabilized (still being written?)");
        return QVariant();
    }

    bool hotPixelRemoval;
    bool useMasterDark;
    QString masterDarkPath;
    {
        QMutexLocker locker(&mConfigMutex);
        hotPixelRemoval = mHotPixelRemovalEnabled;
        useMasterDark = mUseMasterDark;
        masterDarkPath = mMasterDarkPath;
    }

    // loadImageBufferOnly() skips CalcStats()/CalcHisto()/
    // generateQImage() - only the buffer/shape are needed here, and
    // that work would be thrown away: stats/histogram are computed
    // exactly once, consistently for both input modes, when the final
    // stack is re-read in Stacker::onStackSaved(). Debayering is done
    // explicitly below, after hot-pixel/dark correction - not here -
    // since both of those need the raw, still-bayered single-channel
    // data (see this file's own header comment).
    fileio image;
    if (!image.loadImageBufferOnly(path))
    {
        emit conversionFailed(path, "could not read image");
        return QVariant();
    }

    QString error;
    StackerFrame frame;
    frame.origin = path;
    frame.epoch = ingestItem.epoch;

    // BLOB input's own newBLOB() loads with a normal, full loadBlob()
    // call (same as every other module's newBLOB(), e.g. inspector.cpp/
    // sequencer.cpp) - which debayers a color camera's capture before
    // it's even written to the "incoming" file here, so this file can
    // already be 3-channel. Folder-watch input instead gets whatever a
    // capture tool wrote, normally the raw, still-bayered single-
    // channel original. Branch on what's actually in the file rather
    // than assuming either.
    if (image.getStats().channels == 3)
    {
        // Already debayered - hot-pixel/dark don't apply here, same as
        // ALS's own HotPixelRemover, which skips already-color images
        // outright (debayering spreads each sensel across neighbours,
        // so there's no raw per-sensel reading left to correct).
        if (!debayeredToLinearFloatMat(image, frame.data, error))
        {
            emit conversionFailed(path, error);
            return QVariant();
        }
        emit preprocessDiagnostics(path, true, frame.data.channels());
        return QVariant::fromValue(frame);
    }

    cv::Mat raw;
    if (!rawMonoView(image, raw, error))
    {
        emit conversionFailed(path, error);
        return QVariant();
    }

    cv::Mat work;
    raw.convertTo(work, CV_32F);

    if (hotPixelRemoval)
    {
        removeHotPixels(work);
    }

    if (useMasterDark)
    {
        if (!ensureMasterDarkLoaded(masterDarkPath, error))
        {
            emit conversionFailed(path, error);
            return QVariant();
        }
        if (!subtractDark(work, mMasterDark, error))
        {
            emit conversionFailed(path, error);
            return QVariant();
        }
    }

    if (image.isBayered())
    {
        // isBayered() reflects checkDebayer()'s own result, already
        // run inside loadImageBufferOnly() while the file was still
        // open (it needs fptr) - calling checkDebayer() again here,
        // after the file has since been closed, segfaults on the
        // dangling fptr. debayer() itself doesn't touch fptr, so it's
        // fine to call now. Push the corrected values back into
        // fileio's own buffer (raw is a view over it) before it reads
        // them.
        work.convertTo(raw, raw.type());
        image.debayer();
        if (!debayeredToLinearFloatMat(image, frame.data, error))
        {
            emit conversionFailed(path, error);
            return QVariant();
        }
    }
    else
    {
        frame.data = work;
    }

    emit preprocessDiagnostics(path, image.isBayered(), frame.data.channels());

    return QVariant::fromValue(frame);
}
