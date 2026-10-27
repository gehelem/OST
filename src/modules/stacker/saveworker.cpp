#include "saveworker.h"
#include "stackerframe.h"
#include <fileio.h>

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

    QList<fileio::Record> records;
    fileio writer;
    if (!writer.saveAsFITS(mDestinationPath, stats, data.data, FITSImage::Solution(), records, false))
    {
        emit saveFailed(mDestinationPath);
        return item;
    }

    // Re-read what was just written rather than computing min/max/
    // mean ourselves - reuses fileio's own stats (CalcStats(), run as
    // part of loadFits()), same as every other module reading
    // getStats() after a load.
    fileio reader;
    if (reader.loadFits(mDestinationPath))
    {
        FITSImage::Statistic readStats = reader.getStats();
        emit statsReady(readStats.min[0], readStats.max[0], readStats.mean[0]);
    }

    return item;
}
