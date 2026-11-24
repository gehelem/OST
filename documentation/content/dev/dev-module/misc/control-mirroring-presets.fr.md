---
title: Mirroirs de contrôle prêts à l'emploi pour monture/focuser/caméra
weight: 70
description: "giveMeMountControls/giveMeAFocuser/giveMeCameraControls, et leur désactivation pendant qu'une routine automatisée tourne"
---

[Refléter une propriété du device]({{% relref "../indi-modules/mirroring.fr.md" %}}) montre le mécanisme de mirroir bidirectionnel fait à la main, pour une propriété. Pour trois rôles de device bien connus, `IndiModule` offre un paquet prêt à l'emploi qui reflète d'un coup tout un ensemble connu de vecteurs INDI standards — aucune déclaration de propriété nécessaire côté module, elles sont créées à la volée dès que les propriétés INDI correspondantes apparaissent réellement.

## `giveMeMountControls()` : direction, park/unpark, home, vitesse de slew, abort

```cpp
// src/modules/navigator/navigator.cpp / src/modules/parkmanager/parkmanager.cpp
giveMeMountControls();
```

Les deux l'appellent directement — pas besoin de `giveMeADevice("mount", ...)` au préalable, ni d'aucun rôle particulier déclaré.

Un module qui fait tourner sa propre routine de monture automatisée désactive les contrôles reflétés pour la durée de celle-ci, afin qu'un clic manuel depuis le panneau du frontend ne vienne pas se battre avec un slew en cours — puis les réactive à chaque chemin de sortie (succès, échec, abandon, tous pareils). La boucle de centrage de `Navigator` en est l'exemple réel :

```cpp
// src/modules/navigator/navigator.cpp, "gototarget" handler
disableMountControls();
convertSelection();
...
slewToSelection();
```

```cpp
// src/modules/navigator/navigator.cpp, "abortnavigator" handler
releaseSolver();
...
enableMountControls();
```

`enableMountControls()` réapparaît à chacun des points de fin propres à la routine (solve réussi, solve échoué, erreur de device, centrage terminé) — pas seulement à l'abandon explicite montré ci-dessus.

## `giveMeAFocuser()` : direction, position, backlash, vitesse, inversion

```cpp
// src/modules/focus/focus.cpp, src/modules/inspector/inspector.cpp
giveMeAFocuser();
```

Indépendant de `defineMeAsFocuser()` ([Familles prêtes à l'emploi]({{% relref "../indi-modules/families.fr.md" %}})) — `Focus` appelle les deux lui-même, mais `Inspector` appelle `giveMeAFocuser()` seule, sans déclarer aucun rôle de focuser, uniquement pour laisser sa propre UI d'assistant de collimation piloter directement le focuser.

Même schéma de désactivation/réactivation autour de la routine que pour la monture, cette fois pour protéger le balayage d'autofocus propre à `Focus` :

```cpp
// src/modules/focus/focus.cpp, startCoarse()
// Issue #284 - a manual click on the focuser controls panel while
// this routine is in flight would fight its own focuser moves.
// startLoop() deliberately does NOT do this - manually nudging the
// focuser while a loop runs is the whole point of that mode.
disableFocusControls();
```

`enableFocusControls()` est rappelée sur chaque chemin de sortie du balayage (succès, un échec de lecture détecté tôt, abandon) — y compris dans la propre gestion d'abandon de `startLoop()`, même si `startLoop()` elle-même ne les désactive jamais au départ (le commentaire ci-dessus explique pourquoi : pousser le focuser à la main *pendant* une boucle est tout l'intérêt de ce mode).

## `giveMeCameraControls()` : température/refroidissement, binning, ROI de frame, contrôles constructeur

```cpp
// src/modules/inspector/inspector.cpp
giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
giveMeCameraControls();
giveMeAFocuser();
```

`Inspector` est aujourd'hui le seul module du cœur à exercer celui-ci, déclarant lui-même son propre device caméra en premier (contrairement aux mirroirs monture/focuser, celui-ci n'appelle pas `giveMeADevice()` pour vous).

{{% notice style="info" title="disableCameraControls()/enableCameraControls() n'ont pas encore d'usage réel" %}}
Elles existent, avec la même signature et la même intention que la paire monture/focuser ci-dessus, mais aucun module du cœur n'appelle l'une ou l'autre aujourd'hui — `Inspector` ne fait jamais tourner de routine automatisée qui aurait besoin de verrouiller ses contrôles caméra contre un clic manuel.
{{% /notice %}}
