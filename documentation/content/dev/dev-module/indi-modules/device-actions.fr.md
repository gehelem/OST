---
title: Agir sur le device
weight: 40
description: "giveMeAnActions, envoyer un switch INDI standard au device plutôt qu'à l'état interne du module"
---

Module d'exemple : [`helloindiactions`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/helloindiactions).

Dans [Créer des propriétés dynamiquement]({{% relref "../basics/dynamic.fr.md" %}}), le bouton d'action modifiait l'état **interne** du module (`hellodyn`). Ici, l'action modifie réellement quelque chose **sur le device** — le device lui-même la persiste, pas le module.

```cpp
HelloIndiActions::HelloIndiActions(...)
    : IndiModule(...)
{
    giveMeADevice("device", "Device", INDI::BaseDevice::GENERAL_INTERFACE);
    giveMeAnActions();

    OST::ElementBool *saveconfig = new OST::ElementBool("saveconfig", "Save device config", "1", "");
    saveconfig->setDirectEdit(true);
    getProperty("actions")->addElt(saveconfig);
}
```

`giveMeAnActions()` construit la propriété `actions` (vide au départ) ; `addElt()` y ajoute l'élément `saveconfig`, en C++, comme dans [Créer des propriétés dynamiquement]({{% relref "../basics/dynamic.fr.md" %}}) — ce chapitre ne change rien à la façon de construire une propriété, seulement à ce qui se passe quand elle est actionnée.

```cpp
void HelloIndiActions::onExternalEvent(OST::ExtEvent event)
{
    if (event.ev != OST::ExtEvType::SV || event.prpkey != "actions" || event.eltkey != "saveconfig") return;

    sendModNewSwitch(getString("devices", "device"), "CONFIG_PROCESS", "CONFIG_SAVE", ISS_ON);
    getEltBool("actions", "saveconfig")->setValue(false, true);
}
```

`CONFIG_PROCESS`/`CONFIG_SAVE` est un switch INDI standard, présent sur tout driver (sauvegarder la configuration courante) — ce qui rend cet exemple testable contre n'importe quel device connecté, sans dépendre d'une fonctionnalité propre à un simulateur en particulier.
