---
title: Les familles prêtes à l'emploi
weight: 50
description: "defineMeAsFocuser() et les autres defineMeAsXxx() : la version prête à l'emploi de declareFamily()"
---

Module d'exemple : [`helloindifamily`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/helloindifamily) — un vrai module focuser, utilisable comme esclave par `hellomaster` ou par le sequencer.

[Relation maître/esclave]({{% relref "../basics/master-slave.fr.md" %}}) montrait `declareFamily("hello")` — une famille arbitraire, propre à la paire d'exemples. `IndiModule` propose, pour les rôles courants d'un module piloté par INDI, une version prête à l'emploi qui fait tout d'un coup :

```cpp
HelloIndiFamily::HelloIndiFamily(...)
    : IndiModule(...)
{
    giveMeADevice("focuser", "Focuser", INDI::BaseDevice::FOCUSER_INTERFACE);
    defineMeAsFocuser();
}
```

Un seul appel, `defineMeAsFocuser()` :

- déclare la famille `focus` (même mécanisme que `declareFamily()`) ;
- construit les propriétés `parms`, `state` et `actions` d'un focuser, `actions` avec sa règle `AtMostOne` déjà posée entre `abortfocus`/`autofocus`/`loop` — rien à déclarer en JSON ;
- rend `isFocuser()` vrai à partir de là.

`defineMeAsGuider()`, `defineMeAsSequencer()`, `defineMeAsImager()`, `defineMeAsNavigator()` et `defineMeAsPlanner()` suivent le même principe pour les autres rôles ; chacun a son `is...()` associé (`isGuider()`, `isSequencer()`...).

```cpp
void HelloIndiFamily::onExternalEvent(OST::ExtEvent event)
{
    if (event.ev != OST::ExtEvType::SV || event.prpkey != "actions") return;

    // abortfocus/autofocus/loop sont déjà mutuellement exclusifs
    // (AtMostOne, posé par defineMeAsFocuser()) - rien à gérer pour ça.
    if (event.eltkey == "autofocus")
    {
        setStateEvent(OST::Busy, "focusing", "autofocus", "");
        QTimer::singleShot(2000, this, [this]()
        {
            setStateEvent(OST::Ok, "ready", "autofocus", "");
            getEltBool("actions", "autofocus")->setValue(false, true);
        });
    }

    if (event.eltkey == "abortfocus")
    {
        setStateEvent(OST::Ok, "ready", "abortfocus", "");
    }
}
```

Le module n'a plus qu'à réagir aux actions déjà déclarées — `setStateEvent()` (vu dans [Relation maître/esclave]({{% relref "../basics/master-slave.fr.md" %}})) reste le seul moyen de faire avancer son état.
