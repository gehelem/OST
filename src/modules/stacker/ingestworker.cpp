#include "ingestworker.h"
#include "stackerframe.h"
#include <fileio.h>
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

bool toLinearFloatMat(fileio &image, cv::Mat &outMat, QString &error)
{
    FITSImage::Statistic stats = image.getStats();

    if (stats.channels != 1)
    {
        error = QString("color frames are not supported yet (channels=%1)").arg(stats.channels);
        return false;
    }

    int cvType;
    switch (stats.dataType)
    {
        case TBYTE:
            cvType = CV_8U;
            break;
        case TUSHORT:
            cvType = CV_16U;
            break;
        case TFLOAT:
            cvType = CV_32F;
            break;
        case TDOUBLE:
            cvType = CV_64F;
            break;
        default:
            error = QString("unsupported FITS data type (%1)").arg(stats.dataType);
            return false;
    }

    cv::Mat raw(stats.height, stats.width, cvType, image.getImageBuffer());
    raw.convertTo(outMat, CV_32F);
    return true;
}

}

QVariant IngestWorker::process(const QVariant &item)
{
    QString path = item.toString();

    if (!waitUntilFileIsStable(path))
    {
        emit conversionFailed(path, "file never stabilized (still being written?)");
        return QVariant();
    }

    // loadImageBufferOnly() skips CalcStats()/CalcHisto()/
    // generateQImage() - only the buffer/shape are needed here (see
    // toLinearFloatMat() below), and that work would be thrown away:
    // stats/histogram are computed exactly once, consistently for
    // both input modes, when the final stack is re-read in
    // Stacker::onStackSaved().
    fileio image;
    if (!image.loadImageBufferOnly(path))
    {
        emit conversionFailed(path, "could not read image");
        return QVariant();
    }

    StackerFrame frame;
    frame.origin = path;

    QString error;
    if (!toLinearFloatMat(image, frame.data, error))
    {
        emit conversionFailed(path, error);
        return QVariant();
    }

    return QVariant::fromValue(frame);
}
