#include "stackqueue.h"
#include <QMutexLocker>

StackQueue::StackQueue(QObject *parent) : QObject(parent)
{
}

void StackQueue::push(const QVariant &item)
{
    int newSize;
    {
        QMutexLocker locker(&mMutex);
        mItems.enqueue(item);
        newSize = mItems.size();
        mNotEmpty.wakeOne();
    }
    emit sizeChanged(newSize);
}

QVariant StackQueue::pop()
{
    QMutexLocker locker(&mMutex);
    while (mItems.isEmpty() && !mStopping)
    {
        mNotEmpty.wait(&mMutex);
    }

    if (mItems.isEmpty())
    {
        return QVariant();
    }

    QVariant item = mItems.dequeue();
    int newSize = mItems.size();
    locker.unlock();
    emit sizeChanged(newSize);
    return item;
}

void StackQueue::stop()
{
    QMutexLocker locker(&mMutex);
    mStopping = true;
    mNotEmpty.wakeAll();
}

void StackQueue::clear()
{
    QMutexLocker locker(&mMutex);
    mItems.clear();
    locker.unlock();
    emit sizeChanged(0);
}

int StackQueue::size() const
{
    QMutexLocker locker(&mMutex);
    return mItems.size();
}
