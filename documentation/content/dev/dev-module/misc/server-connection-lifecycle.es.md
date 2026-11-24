---
title: Conexión al servidor vs. conexión al device
weight: 130
description: "connectIndi(), connectAllDevices(), y la cadena de arranque totalmente automática de onAfterInit()"
---

[Conectarse a un device]({{% relref "../indi-modules/connecting.es.md" %}}) cubre `connectDevice()` — un device específico. Esta página está un nivel más arriba: conectarse al propio **servidor** INDI, y a todos los devices a la vez.

## `connectIndi()`: conectarse al servidor, usado en todas partes donde un módulo puede (re)conectar manualmente

Llamada desde el propio constructor de un módulo (cuando quiere conectarse de forma anticipada, independiente del flag `startup.indiatstart` tratado abajo) y desde manejadores de acción que conectan un botón de reconexión manual — `Guider` hace ambas cosas, justo al principio de su propia rutina de inicialización:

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

`Navigator`, `Allsky`, `Meteo`, `Parkmanager` e `Inspector` la llaman todos de la misma forma, cada uno justo antes de las llamadas `connectDevice()` a nivel de device que realmente necesitan primero una conexión de servidor en vivo.

## `connectAllDevices()`: todos los devices registrados a la vez, usada de forma independiente por Meteo

```cpp
// src/modules/meteo/meteo.cpp
giveMeAParms();
giveMeAnActions();
connectIndi();
connectAllDevices();
```

`Meteo` llama a ambas directamente en su constructor — sin ningún flag de arranque involucrado, simplemente siempre quiere todos los devices conectados en cuanto se instancia.

## El camino totalmente automático: la propia cadena de arranque de `onAfterInit()`

[Identidad, arranque y espacio en disco]({{% relref "identity-and-lifecycle.es.md" %}}) ya cubre `onAfterInit()` como punto de sobrecarga. Su implementación por defecto en `IndiModule` es lo que realmente implementa `indiatstart`/`devatstart`/`confsatstart` ([Conectarse a un device]({{% relref "../indi-modules/connecting.es.md" %}})) — aquí no hay nada que un módulo deba llamar, ya se ejecuta una vez para cada módulo justo después de la construcción:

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

`connectIndiTimer()`, `OnAfterIndiConnectIndiTimer()` y `OnStartupConnectDevices()` están declarados como slots públicos solo porque la maquinaria de timers/señales de Qt lo exige — ningún módulo del core llama directamente a ninguno de los tres, existen puramente como la maquinaria automática de reintento/arranque conectada internamente por el propio `IndiModule`.

{{% notice style="info" title="disconnectIndi(), disconnectAllDevices(), loadDevicesConfs() siguen el par de acciones servidor/device" %}}
Estos tres (y el propio despacho genérico de `connectAllDevices()`) son también lo que `IndiModule` llama internamente en respuesta a los botones estándar `serveractions`/`devicesactions` (conectar/desconectar servidor, conectar/desconectar/recargar-configuración de todos los devices) — las propias acciones a nivel de protocolo, no algo que el propio código de un módulo llame sobre sí mismo. La llamada directa a `connectAllDevices()` de `Meteo` de arriba es la única excepción: un módulo que elige ejecutar la misma lógica de forma incondicional en el momento de la construcción, enteramente fuera de ese camino gobernado por botones.
{{% /notice %}}
