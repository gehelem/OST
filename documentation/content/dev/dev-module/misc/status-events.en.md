---
title: setStateEvent and the signals property
weight: 50
description: "Reporting a busy/ok/error moment, and what feeds the module's dumped history"
---

## `setStateEvent()`: report a state change with a human-readable reason

```cpp
void setStateEvent(OST::State state, QString statedescription, QString event, QString eventdescription,
                    double valNum = 0.0, int valInt = 0, QString valStr = "");
```

Every core module reports its own busy/ok/error moments through this one call — a light-type `state` (for the frontend's status dot), a short machine-readable `statedescription`/`event` pair, and a human-readable `eventdescription` for the history/log. `Dofassistant` and `Navigator` both report the same three moments of any run — starting, finishing, failing:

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

The last three arguments are an optional numeric/integer/string payload, for an event whose description alone isn't the whole story — `Sequencer` attaches the measured HFR to its own per-frame status update:

```cpp
// src/modules/sequencer/sequencer.cpp, OnSucessSEP()
setStateEvent(OST::Busy, "running", "imagehfr", "image HFR", dta.HFRavg);
```

## Where it writes: the `signals` property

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

`setStateEvent()` assumes a `signals` property already exists — it isn't declared by default in every module's `.json` ([Anatomy of a module]({{% relref "../basics/overview.en.md" %}})), so calling it on a module that never created one crashes on a null `getProperty("signals")`. In practice this is rarely a trap: every `defineMeAsXxx()`/`giveMeAnActions()` helper ([Ready-made families]({{% relref "../indi-modules/families.en.md" %}})) calls `giveMeAState()` internally, which creates `signals` on first use if it doesn't exist yet. A module built on none of those helpers must call `giveMeAState()` itself first — `Monitor` does exactly that:

```cpp
// src/modules/monitor/monitor.cpp
giveMeAnActions();
giveMeAState();
```
