#ifndef STACKER_MODULE_h_
#define STACKER_MODULE_h_
#include <indimodule.h>

#if defined(STACKER_MODULE)
#  define MODULE_INIT Q_DECL_EXPORT
#else
#  define MODULE_INIT Q_DECL_IMPORT
#endif

class MODULE_INIT Stacker : public IndiModule
{
        Q_OBJECT

    public:
        Stacker(QString name, QString label, QString profile, QVariantMap availableModuleLibs);
        ~Stacker();

    public slots:
        void onExternalEvent(OST::ExtEvent event) override;
};

extern "C" MODULE_INIT Stacker *initialize(QString name, QString label, QString profile,
        QVariantMap availableModuleLibs);

#endif
