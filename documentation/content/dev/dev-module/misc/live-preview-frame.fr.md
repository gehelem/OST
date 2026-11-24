---
title: Servir une image d'aperçu en direct
weight: 110
description: "_image, currentImage(), loadImageFromBlob/loadImageFromFits, onStretchModeChanged/refreshPreview, et atomicSaveJpeg"
---

Chaque module imageur ([Capturer une image]({{% relref "../indi-modules/capture.fr.md" %}})) finit par redériver la même petite chaîne : une frame arrive, est chargée dans un buffer de travail, et un aperçu JPEG est écrit pour que le frontend l'affiche. `IndiModule` fournit les pièces ; cette page porte sur leur utilisation sûre.

## `_image` : l'unique frame résidente du module — ne jamais la lire directement

`_image` est un `QSharedPointer<fileio>`, réassigné chaque fois qu'un nouveau BLOB ou fichier FITS est chargé. Le piège : un BLOB arrive (et `_image` est réassignée) sur le propre thread client INDI du module, complètement indépendamment de ce que l'analyse d'une frame précédente est encore en train de faire sur un autre thread. `Inspector` s'est pris ceci en direct, deux fois, dans deux fonctions différentes :

```cpp
// src/modules/inspector/inspector.cpp, refreshPreview()
// A local snapshot, not _image itself: newBLOB()'s own
// loadImageFromBlob() can reassign _image to the next frame at any
// time from the module's INDI client thread - confirmed live,
// crashed on an empty histogram read from a frame this function had
// already moved past _image's own replacement.
QSharedPointer<fileio> img = currentImage();
```

```cpp
// src/modules/inspector/inspector.cpp, analyzeFrame()
// A local snapshot, not _image itself: newBLOB()'s own
// loadImageFromBlob() runs on the module's INDI client thread and can
// reassign _image to the next frame at any time (confirmed live:
// crashed reading a histogram never computed for a frame this
// function had already moved past).
QSharedPointer<fileio> img = currentImage();
```

La règle qui en découle : **ne jamais lire `_image` depuis du code qui survit à un seul appel synchrone** — tout ce qui reprend plus tard dans un callback (un signal de fin de StellarSolver, une sauvegarde asynchrone). Appeler `currentImage()` une fois, garder l'instantané *renvoyé* aussi longtemps que la frame est nécessaire, et lire celui-ci pour le reste de la fonction.

## `loadImageFromBlob()`/`loadImageFromFits()` : l'unique façon autorisée d'assigner `_image`

Les deux appliquent automatiquement `imgparms.stretch` et acceptent un callback `afterLoad`, exécuté avant que le verrou interne soit relâché — l'endroit naturel pour appeler `refreshPreview()` ou calculer des statistiques :

```cpp
// src/modules/dofassistant/dofassistant.cpp, newBLOB()
loadImageFromBlob(b, 64, [this]()
{
    getProperty("image")->setState(OST::Ok, true);
    refreshPreview();
});
```

`loadImageFromFits()` est la même idée à partir d'un fichier déjà sur disque — `Inspector` l'utilise pour laisser l'utilisateur rouvrir une frame précédemment sauvegardée :

```cpp
// src/modules/inspector/inspector.cpp
bool ok = withinWebroot && loadImageFromFits(canonicalRequested, [this]()
{
    ...
});
```

## `refreshPreview()` : à surcharger pour redessiner son propre aperçu

Sans effet par défaut — à surcharger pour redessiner et republier l'aperçu (simple, ou avec une surimpression) à partir de ce que `currentImage()` renvoie à cet instant. La version de `Navigator` est proche de la forme minimale que tout imageur répète :

```cpp
// src/modules/navigator/navigator.cpp
void Navigator::refreshPreview()
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    QImage rawImage = img->getRawQImage();
    QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
    im.setColorTable(rawImage.colorTable());
    int quality = getInt("imgparms", "jpegquality");
    atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);
    OST::ImgData dta = img->ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    ...
}
```

La propre version d'`Inspector` dessine une surimpression de ROI par-dessus le même schéma de base avant de sauvegarder — la surimpression est purement cosmétique, dessinée sur une copie, jamais sur le buffer qu'une quelconque analyse lit réellement.

## `onStretchModeChanged()` : réagir au changement de `imgparms.stretch` par l'utilisateur

Appelée de façon centralisée chaque fois que cet élément change ; l'implémentation par défaut re-étire déjà `_image` et appelle `refreshPreview()` gratuitement. `Stacker` la surcharge à la place, car il ne garde aucune `_image` résidente du tout — il relit sa propre pile FITS déjà sauvegardée depuis le disque à chaque changement de stretch :

```cpp
// src/modules/stacker/stacker.cpp
void Stacker::onStretchModeChanged()
{
    // Re-reads the FITS already on disk from the last stack update -
    // no-op if nothing has been saved yet this session
    // (mStackDestinationPath doesn't exist on disk).
    if (!mStackDestinationPath.isEmpty() && QFileInfo::exists(mStackDestinationPath))
    {
        onStackSaved(mStackDestinationPath);
    }
}
```

## `atomicSaveJpeg()` : pourquoi chaque écriture d'aperçu passe par elle

Un simple `QImage::save()` peut laisser un lecteur (nginx servant `/ostmedia/`, via `sendfile()`) voir un fichier à moitié écrit en pleine écriture. `atomicSaveJpeg()` écrit d'abord dans un fichier temporaire, puis le renomme en place — un renommage est atomique, donc un lecteur concurrent voit toujours soit le fichier complet précédent, soit le nouveau, jamais un fichier partiel. Déclarée `static` sur `Basemodule`, utilisée de façon identique par tout module ayant un aperçu en direct (`Navigator`, `Allsky`, `Guider`, `Inspector`, `Dofassistant`...) :

```cpp
// src/modules/allsky/allsky.cpp, two different previews of the same module
atomicSaveJpeg(imageStacked, getWebroot() + "/" + getModuleName() + "/" + mFolder + "/stacked.jpeg");
atomicSaveJpeg(mKeog,        getWebroot() + "/" + getModuleName() + "/" + mFolder + "/keogram.jpeg");
```

C'était autrefois une copie octet pour octet de la même fonction statique dupliquée dans le `.cpp` propre à chaque module — déplacée vers `Basemodule` précisément pour qu'un correctif à la logique d'écriture-puis-renommage elle-même n'ait plus à se faire qu'une seule fois.
