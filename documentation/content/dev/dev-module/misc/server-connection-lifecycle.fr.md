---
title: Connexion au serveur vs connexion au device
weight: 130
description: "connectIndi(), connectAllDevices(), et la chaîne de démarrage entièrement automatique onAfterInit()"
---

[Se connecter à un device]({{% relref "../indi-modules/connecting.fr.md" %}}) couvre `connectDevice()` — un device précis. Cette page se situe un niveau au-dessus : se connecter au **serveur** INDI lui-même, et à tous les devices d'un coup.

## `connectIndi()` : se connecter au serveur, utilisé partout où un module peut se (re)connecter manuellement

Appelée depuis le propre constructeur d'un module (quand il veut se connecter avidement, indépendamment du drapeau `startup.indiatstart` couvert plus bas) et depuis les gestionnaires d'actions câblant un bouton de reconnexion manuelle — `Guider` fait les deux, tout en haut de sa propre routine d'init :

```cpp
// src/modules/guider/guider.cpp
setStateEvent(OST::Busy, "init", "intialisation", "Guider initialize");
if (connectDevice(getString("devices", "camera")))
{
    connectIndi();
    connectDevice(getString("devices", "camera"));
    connectDevice(getString("devices", "guider"));
    ...
```

`Navigator`, `Allsky`, `Meteo`, `Parkmanager` et `Inspector` l'appellent tous de la même façon, chacun juste avant les appels `connectDevice()` au niveau device qui ont réellement besoin d'une connexion serveur active au préalable.

## `connectAllDevices()` : tous les devices enregistrés d'un coup, utilisé de façon autonome par Meteo

```cpp
// src/modules/meteo/meteo.cpp
giveMeAParms();
giveMeAnActions();
connectIndi();
connectAllDevices();
```

`Meteo` appelle les deux directement dans son constructeur — aucun drapeau de démarrage impliqué, il veut simplement toujours tous ses devices connectés dès qu'il est instancié.

## Le chemin entièrement automatique : la propre chaîne de démarrage d'`onAfterInit()`

[Identité, démarrage et espace disque]({{% relref "identity-and-lifecycle.fr.md" %}}) couvre déjà `onAfterInit()` comme point de surcharge. Son implémentation par défaut dans `IndiModule` est ce qui implémente réellement `indiatstart`/`devatstart`/`confsatstart` ([Se connecter à un device]({{% relref "../indi-modules/connecting.fr.md" %}})) — rien ici n'a besoin d'être appelé par un module, elle tourne déjà une fois pour chaque module juste après la construction :

```cpp
// libs/indimodule.cpp
void IndiModule::onAfterInit()
{
    if (!getBool("startup", "indiatstart")) return;
    connectIndi();
    // connectIndi() itself already schedules OnAfterIndiConnectIndiTimer()
    // 500ms out (device enumeration isn't complete the instant
    // connectServer() returns - INDI streams defDevice/defProperty
    // progressively) - OnStartupConnectDevices() rides the same delay
    // rather than acting on a still-empty device list, but is its own
    // separate one-shot...
    if (getBool("startup", "devatstart") || getBool("startup", "confsatstart"))
        QTimer::singleShot(500, this, &IndiModule::OnStartupConnectDevices);
}

void IndiModule::OnStartupConnectDevices()
{
    if (!getBool("startup", "devatstart")) return;
    connectAllDevices();
    if (getBool("startup", "confsatstart")) loadDevicesConfs();
}
```

`connectIndiTimer()`, `OnAfterIndiConnectIndiTimer()` et `OnStartupConnectDevices()` sont déclarées en tant que slots publics uniquement parce que la machinerie timer/signal de Qt l'exige — aucun module du cœur n'appelle directement l'une des trois, elles existent purement comme la machinerie automatique de réessai/démarrage câblée en interne par `IndiModule` lui-même.

{{% notice style="info" title="disconnectIndi(), disconnectAllDevices(), loadDevicesConfs() suivent la paire d'actions serveur/device" %}}
Ces trois-là (et le dispatch générique propre à `connectAllDevices()`) sont aussi ce qu'`IndiModule` appelle en interne en réponse aux boutons standards `serveractions`/`devicesactions` (connecter/déconnecter le serveur, connecter/déconnecter/recharger-la-config tous les devices) — les actions de niveau protocole elles-mêmes, pas quelque chose que le propre code d'un module appelle sur lui-même. L'appel direct de `Meteo` à `connectAllDevices()` ci-dessus est l'unique exception : un module choisissant de faire tourner la même logique sans condition au moment de la construction, entièrement en dehors de ce chemin piloté par bouton.
{{% /notice %}}
