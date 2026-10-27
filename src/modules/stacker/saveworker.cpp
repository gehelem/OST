#include "saveworker.h"
#include "stackerframe.h"
#include <fileio.h>
#include <cstdio>

void SaveWorker::setDestinationPath(const QString &path)
{
    mDestinationPath = path;
}

QVariant SaveWorker::process(const QVariant &item)
{
    if (mDestinationPath.isEmpty())
    {
        return QVariant();
    }

    if (!item.canConvert<StackerFrame>())
    {
        return QVariant();
    }

    StackerFrame frame = item.value<StackerFrame>();
    const cv::Mat &data = frame.data;

    FITSImage::Statistic stats;
    stats.width = uint16_t(data.cols);
    stats.height = uint16_t(data.rows);
    stats.channels = 1;
    stats.ndim = 2;
    stats.dataType = TFLOAT;
    stats.bytesPerPixel = sizeof(float);
    stats.samples_per_channel = uint32_t(data.cols) * uint32_t(data.rows);

    // Written to a temp path then renamed into place (same pattern as
    // Basemodule::atomicSaveJpeg()) rather than straight to
    // mDestinationPath - saveAsFITS() removes and recreates the file
    // in place, and this path gets overwritten every frame, so
    // Stacker's own re-read of it (onStackSaved(), on a different
    // thread) could otherwise land mid-write and fail to open it.
    const QString tempPath = mDestinationPath + ".tmp";

    QList<fileio::Record> records;
    fileio writer;
    if (!writer.saveAsFITS(tempPath, stats, data.data, FITSImage::Solution(), records, false))
    {
        emit saveFailed(mDestinationPath);
        return item;
    }
    ::rename(tempPath.toLocal8Bit().constData(), mDestinationPath.toLocal8Bit().constData());

    emit saveComplete(mDestinationPath);
    return item;
}
