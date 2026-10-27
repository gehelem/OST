#include "stacker.h"
#include "version.cc"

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
}

Stacker::~Stacker()
{
}

void Stacker::onExternalEvent(OST::ExtEvent event)
{
    Q_UNUSED(event);
}
