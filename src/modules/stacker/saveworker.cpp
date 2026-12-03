#include "saveworker.h"
#include "stackerframe.h"
#include <fileio.h>
#include <cstdio>
#include <cstring>

void SaveWorker::setDestinationPath(const QString &path)
{
    mDestinationPath = path;
}

QVariant SaveWorker::process(const QVariant &item)
{
    if (mDestinationPath.isEmpty())
    {
        emit saveFailed(mDestinationPath);
        return QVariant();
    }

    if (!item.canConvert<StackerFrame>())
    {
        emit saveFailed(mDestinationPath);
        return QVariant();
    }

    StackerFrame frame = item.value<StackerFrame>();
    const cv::Mat &data = frame.data;
    const int channels = data.channels();

    FITSImage::Statistic stats;
    stats.width = uint16_t(data.cols);
    stats.height = uint16_t(data.rows);
    stats.channels = uint8_t(channels);
    stats.ndim = channels > 1 ? 3 : 2;
    stats.dataType = TFLOAT;
    stats.bytesPerPixel = sizeof(float);
    stats.samples_per_channel = uint32_t(data.cols) * uint32_t(data.rows);

    // saveAsFITS()/cfitsio's own NAXIS3 convention (confirmed by
    // reading fits_create_img()'s call) wants a color image as 3
    // contiguous planes - all of R, then all of G, then all of B -
    // not cv::Mat's own interleaved-per-pixel storage. This is the
    // one place in the pipeline that actually needs a planar buffer;
    // accumulation/alignment/warpAffine all work correctly on the
    // normal interleaved cv::Mat kept everywhere else.
    cv::Mat planarBuffer;
    uint8_t *saveBuffer = data.data;
    if (channels > 1)
    {
        std::vector<cv::Mat> planes;
        cv::split(data, planes);
        planarBuffer.create(1, int(data.total()) * channels, CV_32F);
        float *dst = reinterpret_cast<float *>(planarBuffer.data);
        for (const cv::Mat &plane : planes)
        {
            // cv::split() always allocates fresh, contiguous output
            // Mats - safe to copy each plane's bytes in one go.
            memcpy(dst, plane.data, plane.total() * plane.elemSize());
            dst += plane.total();
        }
        saveBuffer = planarBuffer.data;
    }

    // Written to a temp path then renamed into place (same pattern as
    // Basemodule::atomicSaveJpeg()) rather than straight to
    // mDestinationPath - saveAsFITS() removes and recreates the file
    // in place, and this path gets overwritten every frame, so
    // Stacker's own re-read of it (onStackSaved(), on a different
    // thread) could otherwise land mid-write and fail to open it.
    const QString tempPath = mDestinationPath + ".tmp";

    QList<fileio::Record> records;
    fileio writer;
    if (!writer.saveAsFITS(tempPath, stats, saveBuffer, FITSImage::Solution(), records, false))
    {
        emit saveFailed(mDestinationPath);
        return item;
    }
    if (::rename(tempPath.toLocal8Bit().constData(), mDestinationPath.toLocal8Bit().constData()) != 0)
    {
        emit saveFailed(mDestinationPath);
        return item;
    }

    emit saveComplete(mDestinationPath);
    return item;
}
