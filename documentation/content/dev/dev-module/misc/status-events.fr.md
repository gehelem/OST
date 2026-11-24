---
title: setStateEvent et la propriété signals
weight: 50
description: "Rapporter un moment busy/ok/error, et ce qui alimente l'historique dumpé du module"
---

## `setStateEvent()` : rapporter un changement d'état avec une raison lisible par un humain

```cpp
void setStateEvent(OST::State state, QString statedescription, QString event, QString eventdescription,
                    double valNum = 0.0, int valInt = 0, QString valStr = "");
```

Chaque module du cœur rapporte ses propres moments busy/ok/error par cet unique appel — un `state` de type voyant (pour le point de statut du frontend), une paire `statedescription`/`event` courte et lisible par une machine, et une `eventdescription` lisible par un humain pour l'historique/le log. `Dofassistant` et `Navigator` rapportent tous les deux les trois mêmes moments de toute exécution — début, fin, échec :

```cpp
// src/modules/dofassistant/dofassistant.cpp
setStateEvent(OST::Busy, "running",  "startsequence", "Starting dark/offset sequence");
setStateEvent(OST::Ok,   "ready",    "sequencedone",  "Dark/offset sequence finished");
setStateEvent(OST::Error, "error",   "emptysequence", "Sequence is empty");
```

```cpp
// src/modules/navigator/navigator.cpp
setStateEvent(OST::Error, "error", "slewfailed",   "Slew failed");
setStateEvent(OST::Ok,    "ready", "navigatordone", "Navigator done");
```

Les trois derniers arguments forment une charge utile optionnelle numérique/entière/chaîne, pour un événement que la seule description ne raconte pas en entier — `Sequencer` attache le HFR mesuré à sa propre mise à jour de statut par frame :

```cpp
// src/modules/sequencer/sequencer.cpp, OnSucessSEP()
setStateEvent(OST::Busy, "running", "imagehfr", "image HFR", dta.HFRavg);
```

## Où ça écrit : la propriété `signals`

```cpp
// libs/basemodule.cpp
void Basemodule::setStateEvent(...)
{
    QVariantMap m;
    m["state"] = OST::StateToInt(state);
    m["statedescription"] = statedescription;
    m["event"] = event;
    m["eventdescription"] = eventdescription;
    m["val_num"] = valNum;
    m["val_int"] = valInt;
    m["val_str"] = valStr;
    getProperty("signals")->setAll(m);
}
```

`setStateEvent()` suppose qu'une propriété `signals` existe déjà — elle n'est pas déclarée par défaut dans le `.json` de chaque module ([Anatomie d'un module]({{% relref "../basics/overview.fr.md" %}})), donc l'appeler sur un module qui n'en a jamais créé plante sur un `getProperty("signals")` nul. En pratique, ce piège est rare : chaque helper `defineMeAsXxx()`/`giveMeAnActions()` ([Familles prêtes à l'emploi]({{% relref "../indi-modules/families.fr.md" %}})) appelle `giveMeAState()` en interne, qui crée `signals` à la première utilisation si elle n'existe pas encore. Un module qui ne repose sur aucun de ces helpers doit appeler `giveMeAState()` lui-même en premier — `Monitor` fait exactement cela :

```cpp
// src/modules/monitor/monitor.cpp
giveMeAnActions();
giveMeAState();
```
