#include "queueworker.h"
#include "stackqueue.h"
#include <QDebug>
#include <exception>

QueueWorker::QueueWorker(QString name, StackQueue *input, StackQueue *output, QObject *parent)
    : QThread(parent), mName(name), mInput(input), mOutput(output)
{
}

void QueueWorker::stopWorker()
{
    mInput->stop();
}

void QueueWorker::run()
{
    for (;;)
    {
        QVariant item = mInput->pop();
        if (!item.isValid())
        {
            break;
        }

        emit busy();
        // An uncaught exception here would kill the server (OpenCV error, out of memory)
        QVariant result;
        try
        {
            result = process(item);
        }
        catch (const std::exception &e)
        {
            qWarning() << "Stacker" << mName << "frame dropped:" << e.what();
        }
        emit idle();

        if (result.isValid() && mOutput)
        {
            mOutput->push(result);
        }
    }
}
