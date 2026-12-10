#include "elementbase.h"
namespace  OST
{

ElementBase::ElementBase(const QString &key, const QString &label, const QString &order, const QString &hint)
    : mKey(key), mLabel(label), mOrder(order), mHint(hint)
{
    if (order == "") emitLogMessage(OST::LogLevel::Warning, "ElementBase %1 order ko (%2)", {label});
}
ElementBase::~ElementBase()
{

}
void ElementBase::emitLogMessage(OST::LogLevel level, const QString &message, const QVariantList &args)
{
    if (isSignalConnected(QMetaMethod::fromSignal(&ElementBase::logMessage)))
        emit logMessage(level, message, args);
    else
        mPendingLogMessages.append({level, message, args, QString()});
}
void ElementBase::connectNotify(const QMetaMethod &signal)
{
    QObject::connectNotify(signal);
    if (mLogMessageFlushed || signal != QMetaMethod::fromSignal(&ElementBase::logMessage)) return;
    mLogMessageFlushed = true;
    const QList<OST::PendingLogMessage> pending = mPendingLogMessages;
    mPendingLogMessages.clear();
    for (const OST::PendingLogMessage &p : pending)
        emit logMessage(p.level, p.message, p.args);
}

QString ElementBase::key()
{
    return mKey;
}
QString ElementBase::label()
{
    return mLabel;
}
QString ElementBase::order()
{
    return mOrder;
}
QString ElementBase::hint()
{
    return mHint;
}
bool ElementBase::autoUpdate()
{
    return mAutoUpdate;
}
void ElementBase::setAutoUpdate(const bool &v)
{
    mAutoUpdate = v;
}
bool ElementBase::getDirectEdit()
{
    return mDirectEdit;
}
void ElementBase::setDirectEdit(const bool &v)
{
    mDirectEdit = v;
}
bool ElementBase::getBadge()
{
    return mBadge;
}
void ElementBase::setBadge(const bool &b)
{
    mBadge = b;
}
QString ElementBase::getPreIcon()
{
    return mPreIcon;
}
void ElementBase::setPreIcon(QString s)
{
    mPreIcon = s;
}
QString ElementBase::getPostIcon()
{
    return mPostIcon;
}
void ElementBase::setPostIcon(QString s)
{
    mPostIcon = s;
}
QString ElementBase::getGlobalLov()
{
    return mGlobalLov;
}
void ElementBase::setGlobalLov(QString lovName, LovScope scope)
{
    mGlobalLov = lovName;
    mLovScope = scope;
}

void ElementBase::OnLovChanged()
{
    emit lovChanged(this);
}

ValueBase::ValueBase(ElementBase *element): pElement(element)
{

}
ValueBase::~ValueBase()
{

}

}
