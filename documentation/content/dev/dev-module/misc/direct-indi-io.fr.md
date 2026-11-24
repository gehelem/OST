---
title: Lire un switch INDI sans le refléter
weight: 80
description: "getModSwitch pour une lecture ponctuelle, quand une propriété reflétée complète serait excessive"
---

[Refléter une propriété du device]({{% relref "../indi-modules/mirroring.fr.md" %}}) et le [tableau des vecteurs INDI standards]({{% relref "../indi-modules/_index.fr.md" %}}) couvrent le cas bidirectionnel, toujours tenu synchronisé. Parfois, un module a juste besoin de lire un élément switch une fois, de façon synchrone, sans déclarer de propriété pour le suivre en continu.

## `getModSwitch()` : une lecture ponctuelle, optionnelle et non fatale par conception

`Guider` et `Polar` lisent tous les deux le côté du pied de la monture de cette façon — une valeur qui ne compte que pour une fonctionnalité optionnelle, pas digne d'une propriété reflétée complète, et dont l'absence (une monture en fourche ou alt-az ne l'expose pas du tout) ne doit pas bloquer le reste de l'initialisation :

```cpp
// src/modules/guider/guider.cpp
// Get pier side (West or East of pier). Optional: only the
// enablepiersidereverse feature uses it (off by default), and fork / alt-az
// mounts don't expose TELESCOPE_PIER_SIDE. A read failure is not fatal -
// keep the previous value and carry on (do NOT hang init here).
if (!getModSwitch(getString("devices", "guider"), "TELESCOPE_PIER_SIDE", "PIER_WEST", _mountPointingWest))
{
    logWarning("Could not read mount pier side - pier-side reversal disabled for this session");
}
```

`Polar` lit exactement le même vecteur, de la même façon, pour la même raison. Dans les deux cas, le schéma est le même que `getModNumber()` ([Le sélecteur de device et les vecteurs INDI standards]({{% relref "../indi-modules/_index.fr.md" %}})) : passer une référence, vérifier le retour `bool`, continuer en cas d'échec plutôt que de traiter une propriété optionnelle absente comme une erreur.

{{% notice style="info" title="sendModNewText(), getModText(), setCaptureFormat() n'ont pas encore d'usage réel" %}}
`IndiModule` déclare ces méthodes à côté de `sendModNewSwitch()`/`sendModNewNumber()`/`getModNumber()`/`getModSwitch()` — même symétrie texte/switch/vecteur numérique — mais aucun module du cœur n'appelle l'une des trois aujourd'hui.
{{% /notice %}}
