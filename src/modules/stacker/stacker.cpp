#include "stacker.h"
#include "stackqueue.h"
#include "passthroughworker.h"
#include "version.cc"
#include <QTimer>

Stacker *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Stacker *basemodule = new Stacker(name, label, profile, availableModuleLibs);
    return basemodule;
}

Stacker::Stacker(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)
{
    loadOstPropertiesFromFile(":stacker.json");

    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Live stacking module (folder watch or camera BLOB input)");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));

    mPreProcessQueue = new StackQueue(this);
    mAlignStackQueue = new StackQueue(this);
    mPostProcessQueue = new StackQueue(this);
    mSaveQueue = new StackQueue(this);

    // Milestone 2: all four stages are plain passthroughs, replaced
    // one at a time by real logic in later milestones.
    mPreProcessWorker = new PassthroughWorker("pre-process", mPreProcessQueue, mAlignStackQueue, this);
    mAlignStackWorker = new PassthroughWorker("align+stack", mAlignStackQueue, mPostProcessQueue, this);
    mPostProcessWorker = new PassthroughWorker("post-process", mPostProcessQueue, mSaveQueue, this);
    mSaveWorker = new PassthroughWorker("save", mSaveQueue, nullptr, this);

    connect(mPreProcessQueue, &StackQueue::sizeChanged, this, [this](int size)
    {
        logInfo("pre-process queue size: %1", {size});
    });
    connect(mAlignStackQueue, &StackQueue::sizeChanged, this, [this](int size)
    {
        logInfo("align+stack queue size: %1", {size});
    });
    connect(mPostProcessQueue, &StackQueue::sizeChanged, this, [this](int size)
    {
        logInfo("post-process queue size: %1", {size});
    });
    connect(mSaveQueue, &StackQueue::sizeChanged, this, [this](int size)
    {
        logInfo("save queue size: %1", {size});
        if (size == 0)
        {
            logInfo("save queue drained");
        }
    });

    mPreProcessWorker->start();
    mAlignStackWorker->start();
    mPostProcessWorker->start();
    mSaveWorker->start();

    QTimer::singleShot(2000, this, &Stacker::onInjectTestBurst);
}

Stacker::~Stacker()
{
    mPreProcessWorker->stopWorker();
    mAlignStackWorker->stopWorker();
    mPostProcessWorker->stopWorker();
    mSaveWorker->stopWorker();

    mPreProcessWorker->wait();
    mAlignStackWorker->wait();
    mPostProcessWorker->wait();
    mSaveWorker->wait();
}

void Stacker::onExternalEvent(OST::ExtEvent event)
{
    Q_UNUSED(event);
}

void Stacker::onInjectTestBurst()
{
    logInfo("Injecting synthetic test burst into pre-process queue");
    for (int i = 0; i < 50; i++)
    {
        mPreProcessQueue->push(QVariant(i));
    }
}
