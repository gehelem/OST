---
title: Mathématiques d'optique — taille de pixel, échantillonnage, focale
weight: 100
description: "getSampling() (pixels vers secondes d'arc) et setFocalLengthAndDiameter(), utilisés dans focus/guide/solve/capture"
---

## `getSampling()` : l'unique conversion dont a besoin toute mesure basée sur les pixels

Tout module mesurant quelque chose en pixels (HFR d'une étoile, dérive, erreur de centrage) a besoin de l'avoir en secondes d'arc pour que ça ait un sens indépendant de la combinaison caméra/optique utilisée. `getSampling()` est cette conversion, appelée depuis `Focus`, `Guider`, `Inspector`, `Navigator`, `Polar` et `Sequencer` — de loin le helper le plus utilisé de tout ce chapitre :

```cpp
// src/modules/guider/guider.cpp
_dRAvector.push_back(_driftRA * getSampling());
_dDEvector.push_back(_driftDE * getSampling());
```

```cpp
// src/modules/focus/focus.cpp
onLoopFrameMeasured(_solver.HFRavg * getSampling());
```

```cpp
// src/modules/sequencer/sequencer.cpp, OnSucessSEP()
double ech = getSampling();
dta.HFRavg = _solver.HFRavg * ech;
```

En interne, elle combine la taille de pixel et la configuration optique, et refuse de deviner pour un module qui n'est en réalité pas un imageur :

```cpp
// libs/indimodule.cpp
double IndiModule::getSampling()
{
    if (!isImager())
    {
        logWarning("%1 - module is not defined as an imager - defaults to 1", {QString("getSampling")});
        return 1;
    }
    return 206 * getPixelSize(getString("devices", "camera")) / (getFloat("optic", "fl") * getFloat("optic", "red"));
}
```

`isImager()` ici est le côté lecture de `defineMeAsImager()` ([Familles prêtes à l'emploi]({{% relref "../indi-modules/families.fr.md" %}})) — chaque module listé ci-dessus y accède via `defineMeAsFocuser()`/`defineMeAsGuider()`/`defineMeAsSequencer()`, qui regroupent toutes `defineMeAsImager()` à leur tour.

`getPixelSize(deviceName)` est la pièce qui lit réellement `CCD_PIXEL_SIZE` sur le device — aucun module du cœur ne l'appelle directement, `getSampling()` est son seul appelant.

## `setFocalLengthAndDiameter()` : transmettre les chiffres de l'optique au device

Certains drivers (solveurs de champ, simulateurs) ont besoin de connaître eux-mêmes la focale et l'ouverture du télescope, via le vecteur standard `SCOPE_INFO`. `Navigator`, `Allsky` et `Inspector` l'appellent tous juste avant quoi que ce soit qui dépend d'une optique correcte, et abandonnent en cas d'échec :

```cpp
// src/modules/navigator/navigator.cpp
if (!setFocalLengthAndDiameter())
{
    setStateEvent(OST::Error, "error", "badopticparams", "Invalid optic parameters");
    ...
    return;
}
```

`Guider` appelle la même surcharge sans argument sans condition, avec une raison en une ligne expliquant qu'elle ne peut pas être sautée même hors d'une vraie étape dépendant de l'optique :

```cpp
// src/modules/guider/guider.cpp
setFocalLengthAndDiameter(); // Mandatory for simulators to work
```

La forme sans argument est une simple commodité qui lit `optic.fl`/`optic.diam`/`devices.camera` et délègue à une seconde surcharge les prenant explicitement — aucun module du cœur n'appelle celle-ci directement, mais c'est là que se produisent réellement l'aller-retour `SCOPE_INFO` et la validation (focale/diamètre tous deux `>= 1`) :

```cpp
// libs/indimodule.cpp
bool IndiModule::setFocalLengthAndDiameter()
{
    double fl = getFloat("optic", "fl");
    double diam = getFloat("optic", "diam");
    QString dev = getString("devices", "camera");
    return setFocalLengthAndDiameter(dev, fl, diam);
}
```
