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

    emit saveComplete(mDestinationPath);
    return item;
}
