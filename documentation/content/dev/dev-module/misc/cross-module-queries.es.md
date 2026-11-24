---
title: Peticiones entre módulos más allá de otherModuleSetValue
weight: 30
description: "otherModuleRequestPropertyDump, otherModuleRequestProfileLoad, otherModuleCreateLine, y el par RPC otherModuleQuery/onModuleQuery"
---

[Relación master/slave]({{% relref "../basics/master-slave.es.md" %}}) cubre `otherModuleSetValue()` — un módulo escribiendo un único elemento en otro. `Basemodule` ofrece cuatro helpers de petición más para las otras cosas que un master suele necesitar de su slave, todas respondidas de forma asíncrona a través del mismo `onOtherModuleEvent()` ya visto allí.

## `otherModuleRequestPropertyDump()`: obtener todo el estado actual de una propiedad

`Planner` pide a `Navigator` que vuelque su propiedad `actions` justo antes de empezar a manejarla, para que su propio `onOtherModuleEvent()` pueda reaccionar al estado real en que se encuentra en lugar de suponer uno:

```cpp
// src/modules/planner/planner.cpp, proceedToSlew()
otherModuleRequestPropertyDump(getString("slaves", "navigatormodule"), "actions");
```

## `otherModuleRequestProfileLoad()`: hacer que el slave cargue un perfil específico primero

Misma forma que un `PL` que el usuario pulsaría él mismo ([Perfiles y familias, el lado C++]({{% relref "profiles-and-families.es.md" %}})), pero solicitado por el master. `Sequencer` lo usa dos veces, una por cada slave auxiliar, resolviendo cada vez qué perfil pedir a partir de sus propios datos antes de preguntar:

```cpp
// src/modules/sequencer/sequencer.cpp, SMFocusing()
QString focusProfile = getGridString("focusprofiles", "profile", "filter", QString::number(mCurrentFilterIndex));
if (focusProfile.isEmpty())
    focusProfile = getString("focusparameters", "focusprofile");
if (!focusProfile.isEmpty())
    otherModuleRequestProfileLoad(getString("slaves", "focusmodule"), focusProfile);
```

```cpp
// src/modules/sequencer/sequencer.cpp, SMGuideStarting()
QString guideProfile = getString("guideparameters", "guideprofile");
if (!guideProfile.isEmpty())
    otherModuleRequestProfileLoad(getString("slaves", "guidermodule"), guideProfile);
```

`Planner` usa la misma llamada sobre su slave secuenciador antes de entregarle un objetivo, eligiendo el perfil que el usuario escogió en la grilla de planificación en vivo:

```cpp
// src/modules/planner/planner.cpp, proceedToSlew()
otherModuleRequestProfileLoad(getString("slaves", "sequencemodule"), getString("liveplanning", "profile"));
```

## `otherModuleCreateLine()`: añadir una fila a una grilla propiedad de otro módulo

`Navigator` envía el objetivo actualmente seleccionado directamente a la grilla `planning` propia de `Planner`, como una fila nueva, en lugar de fijar cada elemento en una línea existente:

```cpp
// src/modules/navigator/navigator.cpp
QVariantMap eltData;
eltData["object"] = getString("target", "targetname");
eltData["ra"]      = getFloat("target", "targetra");
eltData["dec"]     = getFloat("target", "targetde");
eltData["profile"] = profile;
otherModuleCreateLine(getString("slaves", "plannermodule"), "planning", eltData);
```

## `otherModuleQuery()`/`onModuleQuery()`: hacer una pregunta, recibir una respuesta calculada

Los tres helpers de arriba todos *hacen* algo en el otro módulo. `otherModuleQuery()` es distinto — una llamada RPC genérica, con nombre, para pedirle a un slave que **calcule y devuelva** algo, sin cargar un perfil ni duplicar sus datos. `Planner` pregunta a `Sequencer` cuánto tardaría realmente en ejecutarse un perfil dado, antes de comprometerse a un slew:

```cpp
// src/modules/planner/planner.cpp, before slewing
otherModuleQuery(getString("slaves", "sequencemodule"), "profileduration",
{{"profile", getString("liveplanning", "profile")}});
```

El slave responde sobrecargando `onModuleQuery()` — busca el nombre de la consulta, calcula, devuelve un `QVariantMap`; cualquier cosa no gestionada cae a la implementación base:

```cpp
// src/modules/sequencer/sequencer.cpp
QVariantMap Sequencer::onModuleQuery(const QString &queryName, const QVariantMap &params)
{
    if (queryName == "profileduration")
    {
        // Peek at a stored profile's "sequence" grid without loading it,
        // so this can be asked about any profile regardless of what is
        // currently active (e.g. by the planner, before starting a line).
        double totalSeconds = 0.0;
        QJsonObject obj;
        if (getDbProfile(getClassName(), params["profile"].toString(), obj))
        {
            // ... sums count*exposure across the stored grid ...
        }
        return { {"seconds", totalSeconds} };
    }
    return Basemodule::onModuleQuery(queryName, params);
}
```

La respuesta viaja de vuelta como un evento `OST::EvType::qa`, entregado al `onOtherModuleEvent()` del módulo que preguntó exactamente igual que cualquier otra notificación entre módulos — se vuelve a leer el nombre de la consulta para distinguir entre respuestas pendientes, ya que un módulo puede tener más de una consulta en curso a la vez:

```cpp
// src/modules/planner/planner.cpp, onOtherModuleEvent()
if (mod == getString("slaves", "sequencemodule") && ev == OST::EvType::qa && mWaitingDuration)
{
    QJsonObject q = data.toJsonValue().toObject()["q"].toObject();
    if (q["query"].toString() == "profileduration")
    {
        mWaitingDuration = false;
        double seconds = q["result"].toObject()["seconds"].toDouble();
        // ... decide whether there's still time to slew and shoot ...
    }
}
```

{{% notice style="tip" title="El mismo patrón de flag pendiente que las propias respuestas de otherModuleSetValue" %}}
`mWaitingDuration` juega aquí el mismo papel que los flags `mWaitingSequence`/`mWaitingNavigator` que [Relación master/slave]({{% relref "../basics/master-slave.es.md" %}}) fija antes de un `otherModuleSetValue()` simple — toda petición entre módulos se responde de forma asíncrona, así que el módulo que pregunta siempre necesita recordar qué sigue esperando.
{{% /notice %}}
