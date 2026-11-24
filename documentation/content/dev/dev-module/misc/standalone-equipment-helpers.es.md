---
title: giveMeALocation/giveMeAnImage usados por su cuenta
weight: 60
description: "Los bloques de construcción que defineMeAsXxx() agrupa, llamados directamente cuando un módulo quiere solo uno de ellos"
---

[Familias ya hechas]({{% relref "../indi-modules/families.es.md" %}}) muestra `defineMeAsImager()`/`defineMeAsNavigator()`/`defineMeAsPlanner()` agrupando cada una varios bloques `giveMeAn...()` más pequeños a la vez (`giveMeAnOptic()`, `giveMeAnImage()`, `giveMeALocation()`, `giveMeATarget()`, `giveMeAnEquipment()`). En el core hoy, `giveMeAnOptic()`, `giveMeATarget()` y `giveMeAnEquipment()` solo se usan así, agrupados — ningún módulo llama directamente a ninguno de los tres. Dos de los cinco, sin embargo, son útiles enteramente por su cuenta, para un módulo que quiere solo esa pieza de UI a nivel de equipo sin asumir el rol completo que normalmente viene con ella.

## `giveMeALocation()`: coordenadas del observador, sin ser un `Navigator`

`defineMeAsNavigator()` incluye esto automáticamente, pero `Parkmanager` quiere la misma propiedad `location` (latitud/longitud/elevación, usada para calcular la altitud del sol para su propio horario) sin declararse navegador en absoluto:

```cpp
// src/modules/parkmanager/parkmanager.cpp
Parkmanager::Parkmanager(...)
    : IndiModule(...)
{
    loadOstPropertiesFromFile(":parkmanager.json");
    giveMeAnActions();
    giveMeALocation();
    ...
```

## `giveMeAnImage()`: una previsualización, sin el rol completo de imager

`defineMeAsImager()` también incluye esto, junto con la óptica y el registro de device — `Stacker` solo quiere el par de previsualización `image`/`imgparms` (ver [Capturar una imagen]({{% relref "../indi-modules/capture.es.md" %}})) para su propio stack acumulado, enteramente independiente de cualquier device de captura concreto:

```cpp
// src/modules/stacker/stacker.cpp
// Adds "imgparms" (stretch/jpegquality) and reuses the "image"
// property already defined in stacker.json - same shared definition
// every other imager module gets through defineMeAsImager().
// Preview-only (see onStackSaved()): the saved FITS stays the
// canonical linear accumulation regardless of this setting.
giveMeAnImage();
```

{{% notice style="info" title="createDeviceProperty()" %}}
`IndiModule` también declara un `createDeviceProperty()` de más bajo nivel, aparentemente pensado para dejar que un módulo registre una propiedad de selección de device personalizada fuera del conjunto `giveMeADevice()`/`giveMeAn...()` de arriba. No se llama en ninguna parte del core actual — nada que mostrar aquí, y ninguna afirmación sobre qué tan bien funciona en la práctica.
{{% /notice %}}
