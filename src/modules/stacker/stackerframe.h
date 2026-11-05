#ifndef STACKER_STACKERFRAME_h_
#define STACKER_STACKERFRAME_h_

#include <QMetaType>
#include <QString>
#include <opencv2/core.hpp>

// Payload flowing from the pre-process stage onward: a decoded,
// linear (CV_32F) frame plus its origin for logging. The queue
// feeding pre-process still carries plain file paths (QString) - this
// only exists once a frame has actually been decoded.
struct StackerFrame
{
    cv::Mat data;
    QString origin;
};

Q_DECLARE_METATYPE(StackerFrame)

#endif
