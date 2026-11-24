---
title: setStateEvent und die Property signals
weight: 50
description: "Einen busy/ok/error-Moment melden, und was die gedumpte Historie des Moduls füttert"
---

## `setStateEvent()`: eine Zustandsänderung mit menschenlesbarer Begründung melden

```cpp
void setStateEvent(OST::State state, QString statedescription, QString event, QString eventdescription,
                    double valNum = 0.0, int valInt = 0, QString valStr = "");
```

Jedes Core-Modul meldet seine eigenen busy/ok/error-Momente über genau diesen einen Aufruf — ein leuchttypartiger `state` (für den Statuspunkt im Frontend), ein kurzes, maschinenlesbares Paar `statedescription`/`event` und eine menschenlesbare `eventdescription` für Historie/Log. `Dofassistant` und `Navigator` melden beide dieselben drei Momente jedes Laufs — Start, Ende, Fehlschlag:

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

Die letzten drei Argumente sind eine optionale numerische/ganzzahlige/String-Nutzlast, für ein Ereignis, bei dem die Beschreibung allein nicht die ganze Geschichte erzählt — `Sequencer` hängt den gemessenen HFR an die eigene Statusmeldung pro Frame an:

```cpp
// src/modules/sequencer/sequencer.cpp, OnSucessSEP()
setStateEvent(OST::Busy, "running", "imagehfr", "image HFR", dta.HFRavg);
```

## Wohin es schreibt: die Property `signals`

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

`setStateEvent()` setzt voraus, dass eine Property `signals` bereits existiert — sie wird nicht standardmäßig in der `.json` jedes Moduls deklariert ([Anatomie eines Moduls]({{% relref "../basics/overview.de.md" %}})), daher stürzt der Aufruf auf einem Modul, das nie eine erzeugt hat, bei einem Null-`getProperty("signals")` ab. In der Praxis ist das selten eine Falle: Jeder Helfer `defineMeAsXxx()`/`giveMeAnActions()` ([Fertige Familien]({{% relref "../indi-modules/families.de.md" %}})) ruft intern `giveMeAState()` auf, das `signals` bei erster Verwendung erzeugt, falls noch nicht vorhanden. Ein Modul, das auf keinem dieser Helfer aufbaut, muss `giveMeAState()` selbst zuerst aufrufen — `Monitor` tut genau das:

```cpp
// src/modules/monitor/monitor.cpp
giveMeAnActions();
giveMeAState();
```
