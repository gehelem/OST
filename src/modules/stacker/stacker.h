#ifndef STACKER_MODULE_h_
#define STACKER_MODULE_h_
#include <indimodule.h>

#if defined(STACKER_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

class StackQueue;
class QueueWorker;

class MODULE_INIT Stacker : public IndiModule
{
        Q_OBJECT

    public:
        Stacker(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Stacker();

    public slots:
        void onExternalEvent(OST::ExtEvent event) override;

    private slots:
        // Milestone 2 only: pushes a synthetic burst into the first
        // stage's queue to prove the chain absorbs and drains it
        // without loss. Removed once real ingestion (milestone 3)
        // feeds the pipeline instead.
        void onInjectTestBurst();

    private:
        // Pipeline stages: pre-process -> align+stack -> post-process
        // -> save. Each stage is one dedicated thread fed by its own
        // queue - see notes/NOTES-backend-stacker-module.md.
        StackQueue *mPreProcessQueue;
        StackQueue *mAlignStackQueue;
        StackQueue *mPostProcessQueue;
        StackQueue *mSaveQueue;

        QueueWorker *mPreProcessWorker;
        QueueWorker *mAlignStackWorker;
        QueueWorker *mPostProcessWorker;
        QueueWorker *mSaveWorker;
};

extern "C" MODULE_INIT Stacker *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
