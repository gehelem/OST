---
title: Modules INDI
weight: 20
description: "Écrire un module qui pilote un device INDI (caméra, monture, filtre...)"
---

`IndiModule` (dérive de [`Basemodule`]({{% relref "../basics/overview.fr.md" %}})) ajoute tout ce qu'il faut pour piloter réellement un device sur un bus INDI. Tout ce que couvre [Les bases]({{% relref "../basics/_index.fr.md" %}}) reste valable — propriétés, éléments, mise à jour, grilles, profils, maître/esclave — `IndiModule` l'hérite intégralement et y ajoute une seconde couche.

## Une classe, deux héritages

```cpp
class IndiModule : public Basemodule, public INDI::BaseClient
```

Un `IndiModule` est à la fois un module OST **et** un vrai client INDI. Un développeur déjà habitué à écrire un client INDI (Ekos, un driver tiers, un script) retrouve directement les méthodes qu'il connaît : `connectServer()`, `newDevice()`, `updateProperty()`... — rien à réapprendre côté bus INDI.

## Deux couches de callbacks

`IndiModule` intercepte lui-même les callbacks bruts d'`INDI::BaseClient` (`newDevice`, `newProperty`, `removeProperty`, `updateProperty`) pour faire sa propre comptabilité interne (rafraîchir la liste de valeurs des devices, la connexion automatique au démarrage...), puis appelle une version publique, virtuelle, pensée pour être surchargée par le module concret :

```
newDevice()       (privé, IndiModule)  →  onNewDevice()       (virtuel, à surcharger)
newProperty()     (privé, IndiModule)  →  onNewProperty()     (virtuel, à surcharger)
removeProperty()  (privé, IndiModule)  →  onRemoveProperty()  (virtuel, à surcharger)
```

`updateProperty()` est une exception : il est **protégé**, pas privé, précisément pour qu'un module qui a besoin d'un accès plus direct (capture d'image, voir plus bas) puisse le surcharger lui-même — à condition de rappeler `IndiModule::updateProperty(property)` en premier, sous peine de perdre le rafraîchissement automatique de `devices.*` à la connexion.

{{% notice style="tip" title="onUpdateProperty() suffit dans l'immense majorité des cas" %}}
Surcharger `onUpdateProperty()` (public, virtuel) plutôt que `updateProperty()` (protégé) directement — c'est ce que font `helloindi` et `helloindiwrite` ci-dessous. Seul un module qui a besoin de distinguer un type de propriété très tôt dans la chaîne, comme une capture d'image (BLOB), a une raison de surcharger `updateProperty()` lui-même.
{{% /notice %}}

## Le device-picker : `giveMeADevice()`

```cpp
giveMeADevice("device", "Device", INDI::BaseDevice::GENERAL_INTERFACE);
```

Ajoute un élément de sélection dans la propriété `devices` (créée à la volée), dont la liste de valeurs ne propose que les devices réellement présents sur le bus INDI et exposant l'interface demandée (`GENERAL_INTERFACE`, `TELESCOPE_INTERFACE`, `CCD_INTERFACE`, `FOCUSER_INTERFACE`...). Le nom passé en premier argument (`"device"` ici) est la clé de l'élément dans `devices` — `getString("devices", "device")` retrouve le device choisi par l'utilisateur.

## Les cinq exemples

Chaque exemple ajoute une seule notion à la précédente :

{{% children description="true" %}}
