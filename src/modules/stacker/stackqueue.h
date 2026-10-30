#ifndef STACKER_STACKQUEUE_h_
#define STACKER_STACKQUEUE_h_

#include <QObject>
#include <QVariant>
#include <QQueue>
#include <QMutex>
#include <QWaitCondition>

// Thread-safe FIFO used between pipeline stages. A burst of items
// piles up here instead of triggering concurrent processing - that is
// what keeps a single consuming thread per stage safe on small
// machines (see notes/NOTES-backend-stacker-module.md).
class StackQueue : public QObject
{
        Q_OBJECT
    public:
        explicit StackQueue(QObject *parent = nullptr);

        void push(const QVariant &item);

        // Blocks until an item is available or stop() is called.
        // Returns an invalid QVariant once stopped and drained - the
        // caller must treat that as "exit now".
        QVariant pop();

        // Wakes any blocked pop() so its worker thread can exit.
        void stop();

        // Discards every pending item without processing it.
        void clear();

        int size() const;

    signals:
        void sizeChanged(int size);

    private:
        QQueue<QVariant> mItems;
        mutable QMutex mMutex;
        QWaitCondition mNotEmpty;
        bool mStopping = false;
};

#endif
