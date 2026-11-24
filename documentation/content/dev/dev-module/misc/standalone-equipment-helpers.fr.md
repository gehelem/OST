---
title: giveMeALocation/giveMeAnImage utilisés seuls
weight: 60
description: "Les briques que defineMeAsXxx() regroupe, appelées directement quand un module n'en veut qu'une"
---

[Familles prêtes à l'emploi]({{% relref "../indi-modules/families.fr.md" %}}) montre `defineMeAsImager()`/`defineMeAsNavigator()`/`defineMeAsPlanner()`, chacune regroupant d'un coup plusieurs briques `giveMeAn...()` plus petites (`giveMeAnOptic()`, `giveMeAnImage()`, `giveMeALocation()`, `giveMeATarget()`, `giveMeAnEquipment()`). Dans le cœur aujourd'hui, `giveMeAnOptic()`, `giveMeATarget()` et `giveMeAnEquipment()` ne sont jamais utilisées que de cette façon, groupées — aucun module n'appelle directement l'une des trois. Deux des cinq, en revanche, sont utiles entièrement seules, pour un module qui ne veut qu'un seul morceau d'UI de niveau équipement sans endosser le rôle complet qui l'accompagne normalement.

## `giveMeALocation()` : coordonnées de l'observateur, sans être un `Navigator`

`defineMeAsNavigator()` tire ceci automatiquement, mais `Parkmanager` veut la même propriété `location` (latitude/longitude/élévation, utilisée pour calculer la hauteur du soleil pour son propre planning) sans se déclarer navigateur du tout :

```cpp
// src/modules/parkmanager/parkmanager.cpp
Parkmanager::Parkmanager(...)
    : IndiModule(...)
{
    loadOstPropertiesFromFile(":parkmanager.json");
    giveMeAnActions();
    giveMeALocation();
    ...
```

## `giveMeAnImage()` : un aperçu, sans le rôle complet d'imageur

`defineMeAsImager()` tire aussi ceci, avec l'optique et l'enregistrement de device — `Stacker` ne veut que la paire d'aperçu `image`/`imgparms` (voir [Capturer une image]({{% relref "../indi-modules/capture.fr.md" %}})) pour son propre empilement accumulé, entièrement indépendant de tout device de capture particulier :

```cpp
// src/modules/stacker/stacker.cpp
// Adds "imgparms" (stretch/jpegquality) and reuses the "image"
// property already defined in stacker.json - same shared definition
// every other imager module gets through defineMeAsImager().
// Preview-only (see onStackSaved()): the saved FITS stays the
// canonical linear accumulation regardless of this setting.
giveMeAnImage();
```

{{% notice style="info" title="createDeviceProperty()" %}}
`IndiModule` déclare aussi un `createDeviceProperty()` de plus bas niveau, apparemment destiné à laisser un module enregistrer une propriété de sélection de device personnalisée en dehors de l'ensemble `giveMeADevice()`/`giveMeAn...()` ci-dessus. Il n'est appelé nulle part dans le cœur actuel — rien à montrer ici, et aucune garantie sur son bon fonctionnement en pratique.
{{% /notice %}}
