---
title: Contrôles manuels tout prêts
weight: 60
description: "giveMeAFocuser() : miroir des propriétés INDI brutes d'un device, en panneau tout prêt, sans aucun code à écrire"
---

Module d'exemple : [`hellofocuscontrols`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellofocuscontrols).

{{% notice style="warning" title="À ne pas confondre avec defineMeAsFocuser()" %}}
Malgré le nom proche, ceci n'a rien à voir avec `defineMeAsFocuser()` des [Familles toutes prêtes]({{% relref "families.fr.md" %}}). Celle-ci déclare le rôle/famille "focus" au niveau OST (`parms`/`signals`/`actions`, utilisable comme cible master/slave ou séquenceur). `giveMeAFocuser()` ici est un mécanisme complètement différent, sans rapport : un miroir générique des **propriétés INDI brutes de contrôle** du focuser, pour un panneau de contrôle manuel. Un module peut utiliser l'un, l'autre, les deux, ou aucun — rien dans l'un ne requiert ni n'implique l'autre.
{{% /notice %}}

## Un seul appel, tout un panneau

```cpp
HelloFocusControls::HelloFocusControls(...)
    : IndiModule(...)
{
    giveMeAFocuser();
}
```

Cette seule ligne enregistre elle-même `devices`."focuser"` (`giveMeADevice()` en interne, aucun appel séparé nécessaire) et fait entrer ce module dans le mécanisme de miroir d'une liste fixe de propriétés INDI liées au focuser — direction, position absolue/relative, max, sync, abort, reverse, backlash (toggle + steps), speed, timer — dès qu'elles apparaissent sur le focuser connecté. Rien d'autre à écrire : `newProperty()`/`updateProperty()` propres à `IndiModule` construisent et rafraîchissent ce miroir de façon générique, et `onExternalEventIndi()` (également déjà dans `IndiModule`, avant le propre `onExternalEvent()` du module dans la [chaîne d'événements]({{% relref "../basics/overview.fr.md" %}})) renvoie chaque écriture directement vers le device — aucune déclaration JSON, aucun code `onExternalEvent`, pour rien de tout cela.

`giveMeMountControls()` et `giveMeCameraControls()` suivent exactement le même principe pour une monture et une caméra, chacune avec sa propre liste fixe de propriétés — voir l'en-tête d'`IndiModule` pour les trois listes complètes. `giveMeCameraControls()` est la seule exception qui n'enregistre **pas** son propre device : presque tous les modules imageurs appellent déjà `giveMeADevice("camera", ...)` de leur côté, souvent sous leur propre libellé.

{{% notice style="info" title="Les écritures contournent sendModNewSwitch()/Number() volontairement" %}}
Le renvoi ci-dessus parle au device via l'API native d'`INDI::BaseClient` (`dp.getSwitch()`/`getNumber()` + `sendNewSwitch()`/`sendNewNumber()`), pas les helpers `sendModNewSwitch()`/`sendModNewNumber()` vus dans [Agir sur le device]({{% relref "device-actions.fr.md" %}}) : ceux-ci imposent leur propre gestion de l'exclusivité, ce qui effacerait tous les autres éléments d'une propriété comme `TELESCOPE_PARK` dès qu'on en désactive un — exactement le genre de raccourci "lire, changer un seul, renvoyer tout le vecteur" contre lequel met en garde l'avertissement de ce chapitre pour une propriété où plusieurs éléments comptent à la fois.
{{% /notice %}}

## Verrouiller le panneau pendant une routine automatisée

```cpp
void HelloFocusControls::onExternalEvent(OST::ExtEvent event)
{
    if (event.eltkey == "simulatebusy" && getBool(event.prpkey, event.eltkey))
    {
        disableFocusControls();
        // ... routine en cours ...
        enableFocusControls();
    }
}
```

`disableFocusControls()`/`enableFocusControls()` verrouillent/déverrouillent en lecture seule, côté client, l'ensemble des propriétés de contrôle du focuser mirorées en une fois — ne font rien si `giveMeAFocuser()` n'a jamais été appelé, ou si aucune de ces propriétés n'existe encore. Le vrai module core `Focus` les appelle autour de ses propres séquences d'autofocus/loop, pour la même raison que [Verrouiller une propriété pendant une opération longue]({{% relref "families.fr.md" %}}) verrouille `parms` : un clic manuel sur le panneau ci-dessus ne doit pas percuter une routine déjà en cours. `giveMeMountControls()`/`giveMeCameraControls()` ont chacune leur propre paire `disable`/`enable`, indépendante de celle-ci.
