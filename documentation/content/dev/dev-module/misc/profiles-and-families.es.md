---
title: Perfiles y familias, el lado C++
weight: 20
description: "Qué llaman realmente PL/PS, getCurrentProfile, y el lado de lectura de declareFamily"
---

[Perfiles]({{% relref "../basics/profiles.es.md" %}}) cubre los eventos de protocolo `PL`/`PS` desde el punto de vista del cliente. Esta página cubre el mismo mecanismo desde dentro del módulo — los métodos reales de `Basemodule` que esos dos eventos terminan llamando, y el puñado de accesores relacionados.

## `PL`/`PS` no son más que `loadProfile()`/`saveProfile()` sobre `this`

`Basemodule::onExternalEventBase()` — el primer hook en la cadena de eventos (ver [La cadena de eventos]({{% relref "../basics/overview.es.md" %}})) — gestiona `PL`/`PS` llamando directamente a estos dos métodos sobre sí mismo:

```cpp
// libs/basemodule.cpp, onExternalEventBase()
if (this->loadProfile(o["profile"].toString()))
    ...
if (this->saveProfile(o["profile"].toString()))
    ...
```

```cpp
bool saveProfile(const QString &pProfileName);
bool loadProfile(const QString &pProfileName);
```

Ningún módulo del core llama hoy a ninguno de los dos sobre sí mismo — el camino de protocolo de arriba ya cubre el caso normal (el usuario pulsando cargar/guardar en el frontend). Un módulo solo los llamaría directamente para algo que el protocolo no ofrece, por ejemplo autoguardar silenciosamente el estado actual bajo un nombre fijo en algún timer interno, o cargar un preset con nombre en respuesta a su propia lógica en lugar de a un clic del usuario.

El controlador, por su parte, llama a `loadProfile()` **sobre otros módulos** desde fuera — una vez al arrancar para el datastore global compartido, y de nuevo cada vez que un módulo se (re)carga con un perfil específico ya elegido:

```cpp
// src/controller.cpp
mGlobalDatastore->loadProfile("default");
...
mod->loadProfile(profile);
```

## `getCurrentProfile()`: qué perfil es este, ahora mismo

Accesor simple para el nombre cargado o guardado la última vez — usado donde un módulo necesita sellar su propia salida con el perfil que la produjo, en lugar de poner a fuego `"default"` o dejarlo fuera:

```cpp
// src/modules/sequencer/sequencer.cpp, writeLiveSequenceStats()
QString profile = getCurrentProfile();
...
// written into sequence-report-<timestamp>.txt's header, and into
// sequence-history.json's per-run record
```

`getCurrentProfileChanged()` es el booleano compañero — verdadero en cuanto algo ha cambiado desde que el perfil se cargó/guardó por última vez, falso justo después de cualquiera de los dos. Ningún módulo del core lo lee sobre sí mismo; existe para el dump enviado al frontend, para que la UI pueda mostrar un indicador de cambios sin guardar:

```cpp
// libs/utils/modulejsondumper.cpp
profile["name"]    = mod->getCurrentProfile();
profile["changed"] = mod->getCurrentProfileChanged();
```

## `getFamilies()`/`hasFamily()`: el lado de lectura de `declareFamily()`

[Familias ya hechas]({{% relref "../indi-modules/families.es.md" %}}) muestra `declareFamily()`/`defineMeAsXxx()` — cómo un módulo anuncia una capacidad. `getFamilies()` (la `QStringList` completa) y `hasFamily(const QString &family)` (una comprobación sí/no) son cómo se lee eso de vuelta. En el core, solo el controlador la lee — para mantener cada lista de valores `family-<name>` a medida que los módulos cargan y descargan:

```cpp
// src/controller.cpp
for (const QString &family : mod->getFamilies())
    ...
```

Ningún módulo del core llama hoy a `getFamilies()`/`hasFamily()` sobre sí mismo ni sobre otro módulo, pero ambos son públicos — un módulo que se comporte de forma distinta según sus propias capacidades declaradas (en lugar de un flag fijo `isFocuser()`/`isGuider()`/..., ya mencionado de paso en [Familias ya hechas]({{% relref "../indi-modules/families.es.md" %}})) recurriría a `hasFamily("guiding")` en lugar de volver a derivarlo desde cero.
