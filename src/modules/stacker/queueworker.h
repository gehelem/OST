#ifndef STACKER_QUEUEWORKER_h_
#define STACKER_QUEUEWORKER_h_

#include <QThread>
#include <QVariant>

class StackQueue;

// One dedicated thread per pipeline stage: pulls one item at a time
// from mInput, processes it, pushes the result to mOutput (if any).
// Never more than one item in flight for this stage regardless of
// arrival rate - bursts pile up in mInput instead of spawning
// concurrent work (see notes/NOTES-backend-stacker-module.md).
class QueueWorker : public QThread
{
        Q_OBJECT
    public:
        QueueWorker(QString name, StackQueue *input, StackQueue *output, QObject *parent = nullptr);

        // Unblocks the worker's pop() so run() can exit; caller still
        // has to QThread::wait() afterwards.
        void stopWorker();

    signals:
        void busy();
        void idle();

    protected:
        void run() override;

        // Returns an invalid QVariant to drop the item instead of
        // forwarding it to mOutput.
        virtual QVariant process(const QVariant &item) = 0;

        QString mName;

    private:
        StackQueue *mInput;
        StackQueue *mOutput;
};

#endif
