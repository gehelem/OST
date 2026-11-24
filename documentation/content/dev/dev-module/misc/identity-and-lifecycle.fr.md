---
title: Identité, démarrage et espace disque
weight: 10
description: "getWebroot, getMinFreePercent, getClassName, et le hook de démarrage onAfterInit"
---

Ce chapitre n'a pas de module d'exemple unique à parcourir, contrairement aux deux précédents : chaque sujet ci-dessous est un helper `Basemodule`/`IndiModule` autonome, montré à travers la façon dont un module du cœur (`src/modules/...`) l'utilise aujourd'hui réellement — pas la série pédagogique `hello*`.

## `getWebroot()` : où un module écrit ses propres fichiers

Tout fichier qu'un module expose au frontend (un aperçu JPEG, un FITS sauvegardé, un dossier d'archive) va sous la même racine web, un sous-dossier par module :

```cpp
// src/modules/allsky/allsky.cpp
QDir dir;
dir.mkdir(getWebroot() + "/" + getModuleName());
dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder);
dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder + "/images");
```

`getModuleName()` (le nom de cette instance, pas de sa classe — voir [Type, template et famille]({{% relref "../basics/types.fr.md" %}})) évite que deux instances de la même classe de module n'entrent en collision sur le disque. `Navigator` suit le même schéma pour son propre aperçu en direct :

```cpp
// src/modules/navigator/navigator.cpp
atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);
```

(`atomicSaveJpeg()` lui-même est couvert dans [Servir une image d'aperçu en direct]({{% relref "live-preview-frame.fr.md" %}}).)

## `getMinFreePercent()` : le garde-fou disque-plein que chaque module de capture répète

Sauvegarder une frame sur un disque presque plein est un vrai mode de défaillance, pas une hypothèse — plusieurs modules du cœur s'en protègent avec exactement la même forme de vérification juste avant l'écriture :

```cpp
// src/modules/sequencer/sequencer.cpp, newBLOB()
QStorageInfo storage(mCurrentFolder);
qint64 freeBytes  = storage.bytesFree();
qint64 totalBytes = storage.bytesTotal();
if (totalBytes > 0 && freeBytes * 100 / totalBytes < getMinFreePercent())
{
    logWarning("Sequencer: disk too full (%1 MB free, threshold %2%) — FITS not saved: %3",
    {freeBytes / (1024 * 1024), getMinFreePercent(), mCurrentFolder});
}
```

`Allsky` et `Dofassistant` répètent la même paire `QStorageInfo`/`getMinFreePercent()` avant leurs propres sauvegardes. Le seuil lui-même (un pourcentage, pas une taille absolue) est fixé pour tout le serveur par le contrôleur — un module n'appelle jamais le `setMinFreePercent()` correspondant, il ne fait que le lire.

## `getClassName()` : stockage par type, indépendant du nom de l'instance

`getClassName()` renvoie le vrai type C++/bibliothèque du module (`"Sequencer"`, `"Focus"`...), l'identité sur laquelle s'indexent les profils et les données stockées par type — jamais le nom de l'instance (`getModuleName()`) ni le template d'affichage (voir [Type, template et famille]({{% relref "../basics/types.fr.md" %}})). `Sequencer` l'utilise pour retrouver le profil *stocké* d'une autre instance sans le charger, de sorte qu'un planificateur puisse interroger la durée d'une séquence quel que soit le profil actuellement actif :

```cpp
// src/modules/sequencer/sequencer.cpp, onModuleQuery()
QJsonObject obj;
if (getDbProfile(getClassName(), params["profile"].toString(), obj))
{
    // obj is this profile's own stored JSON, as last saved — not the
    // live datastore, and not necessarily the profile currently loaded.
    ...
}
```

## `onAfterInit()` : s'exécute une seule fois, juste après la construction — et doit chaîner vers le parent

`IndiModule::onAfterInit()` est ce qui implémente réellement `indiatstart`/`devatstart`/`confsatstart` ([Se connecter à un device]({{% relref "../indi-modules/connecting.fr.md" %}})) — se connecter au serveur INDI et/ou à ses devices une seule fois, juste après l'instanciation du module (`Controller::loadModule()`), jamais reconsidéré lors d'une reconnexion manuelle ultérieure. Un module qui a besoin de sa propre étape de démarrage ponctuelle le surcharge aussi, mais **doit** appeler l'implémentation parente en premier, sous peine que la connexion de démarrage s'arrête silencieusement pour lui :

```cpp
// src/modules/allsky/allsky.cpp
void Allsky::onAfterInit(void)
{
    IndiModule::onAfterInit();
    checkArchives();
};
```

```cpp
// src/modules/parkmanager/parkmanager.cpp
void Parkmanager::onAfterInit(void)
{
    IndiModule::onAfterInit();
}
```

La surcharge de `Parkmanager` ne fait rien de plus que le chaînage lui-même — elle existe uniquement pour qu'un lecteur cherchant « que se passe-t-il au démarrage » trouve une surcharge explicite et retrouvable plutôt que de se demander si le comportement a été oublié.

{{% notice style="info" title="Non couverts ici : killMe, sendDump, getModuleInfo, getAvailableModuleLibs, getHelpContent, setMinFreePercent" %}}
Ceux-là vivent aussi sur `Basemodule`, mais c'est l'API propre du **contrôleur** pour gérer une instance de module depuis l'extérieur (la lister, interroger ses métadonnées, la décharger, fixer le seuil disque ci-dessus) — aucun module du cœur ne les appelle sur lui-même. Ils relèvent du côté contrôleur/architecture de la documentation, pas de « ce qu'un module peut faire », qui est le périmètre de ce chapitre.
{{% /notice %}}
