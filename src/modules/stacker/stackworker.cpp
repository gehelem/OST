#include "stackworker.h"
#include "stackerframe.h"
#include "stackresetsentinel.h"
#include <opencv2/imgproc.hpp>

QVariant StackWorker::process(const QVariant &item)
{
    if (item.canConvert<StackResetSentinel>())
    {
        mAccumulator.reset();
        emit stackSizeChanged(0);
        return QVariant();
    }

    if (!item.canConvert<StackerFrame>())
    {
        return QVariant();
    }

    StackerFrame frame = item.value<StackerFrame>();

    if (!mAccumulator.addFrame(frame.data))
    {
        return QVariant();
    }

    emit stackSizeChanged(mAccumulator.size());

    cv::Mat stacked = mAccumulator.result();

    cv::Mat normalized;
    cv::normalize(stacked, normalized, 0, 255, cv::NORM_MINMAX, CV_8U);
    QImage preview(normalized.data, normalized.cols, normalized.rows, int(normalized.step), QImage::Format_Grayscale8);
    emit stackPreviewReady(preview.copy());

    StackerFrame result;
    result.data = stacked;
    result.origin = frame.origin;
    return QVariant::fromValue(result);
}
