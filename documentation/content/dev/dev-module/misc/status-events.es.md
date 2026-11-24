---
title: setStateEvent y la propiedad signals
weight: 50
description: "Informar de un momento busy/ok/error, y qué alimenta el historial volcado del módulo"
---

## `setStateEvent()`: informar de un cambio de estado con una razón legible por humanos

```cpp
void setStateEvent(OST::State state, QString statedescription, QString event, QString eventdescription,
                    double valNum = 0.0, int valInt = 0, QString valStr = "");
```

Todo módulo del core informa de sus propios momentos busy/ok/error mediante esta única llamada — un `state` de tipo luz (para el punto de estado del frontend), un par `statedescription`/`event` corto y legible por máquina, y un `eventdescription` legible por humanos para el historial/log. `Dofassistant` y `Navigator` informan ambos de los mismos tres momentos de cualquier ejecución — empezar, terminar, fallar:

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

Los últimos tres argumentos son una carga útil numérica/entera/string opcional, para un evento cuya descripción sola no cuenta toda la historia — `Sequencer` adjunta el HFR medido a su propia actualización de estado por trama:

```cpp
// src/modules/sequencer/sequencer.cpp, OnSucessSEP()
setStateEvent(OST::Busy, "running", "imagehfr", "image HFR", dta.HFRavg);
```

## Dónde escribe: la propiedad `signals`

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

`setStateEvent()` asume que ya existe una propiedad `signals` — no se declara por defecto en el `.json` de todos los módulos ([Anatomía de un módulo]({{% relref "../basics/overview.es.md" %}})), así que llamarla en un módulo que nunca creó una provoca un crash sobre un `getProperty("signals")` nulo. En la práctica esto rara vez es una trampa: todo helper `defineMeAsXxx()`/`giveMeAnActions()` ([Familias ya hechas]({{% relref "../indi-modules/families.es.md" %}})) llama internamente a `giveMeAState()`, que crea `signals` en su primer uso si todavía no existe. Un módulo que no se construya sobre ninguno de esos helpers debe llamar él mismo a `giveMeAState()` primero — `Monitor` hace exactamente eso:

```cpp
// src/modules/monitor/monitor.cpp
giveMeAnActions();
giveMeAState();
```
