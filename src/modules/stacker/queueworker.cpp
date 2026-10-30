#include "queueworker.h"
#include "stackqueue.h"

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
        QVariant result = process(item);
        emit idle();

        if (result.isValid() && mOutput)
        {
            mOutput->push(result);
        }
    }
}
