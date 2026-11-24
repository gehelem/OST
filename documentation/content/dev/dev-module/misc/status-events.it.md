---
title: setStateEvent e la proprietà signals
weight: 50
description: "Segnalare un momento busy/ok/error, e cosa alimenta la storia dump del modulo"
---

## `setStateEvent()`: segnalare un cambio di stato con un motivo leggibile da un umano

```cpp
void setStateEvent(OST::State state, QString statedescription, QString event, QString eventdescription,
                    double valNum = 0.0, int valInt = 0, QString valStr = "");
```

Ogni modulo del core segnala i propri momenti busy/ok/error tramite questa unica chiamata — uno `state` di tipo luce (per il pallino di stato nel frontend), una coppia `statedescription`/`event` corta e leggibile da macchina, e un `eventdescription` leggibile da umano per la storia/log. `Dofassistant` e `Navigator` segnalano entrambi gli stessi tre momenti di qualsiasi esecuzione — inizio, fine, fallimento:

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

Gli ultimi tre argomenti sono un payload opzionale numerico/intero/stringa, per un evento la cui sola descrizione non racconta tutta la storia — `Sequencer` allega l'HFR misurato al proprio aggiornamento di stato per ogni frame:

```cpp
// src/modules/sequencer/sequencer.cpp, OnSucessSEP()
setStateEvent(OST::Busy, "running", "imagehfr", "image HFR", dta.HFRavg);
```

## Dove scrive: la proprietà `signals`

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

`setStateEvent()` presuppone che una proprietà `signals` esista già — non è dichiarata di default nel `.json` di ogni modulo ([Anatomia di un modulo]({{% relref "../basics/overview.it.md" %}})), quindi chiamarla su un modulo che non ne ha mai creata una va in crash su un `getProperty("signals")` nullo. In pratica questa è raramente una trappola: ogni helper `defineMeAsXxx()`/`giveMeAnActions()` ([Famiglie pronte all'uso]({{% relref "../indi-modules/families.it.md" %}})) chiama internamente `giveMeAState()`, che crea `signals` al primo utilizzo se non esiste ancora. Un modulo costruito senza nessuno di questi helper deve chiamare prima `giveMeAState()` da solo — `Monitor` fa esattamente questo:

```cpp
// src/modules/monitor/monitor.cpp
giveMeAnActions();
giveMeAState();
```
