---
title: Serververbindung vs. Geräteverbindung
weight: 130
description: "connectIndi(), connectAllDevices() und die vollständig automatische Startkette von onAfterInit()"
---

[Mit einem Gerät verbinden]({{% relref "../indi-modules/connecting.de.md" %}}) behandelt `connectDevice()` — ein bestimmtes Gerät. Diese Seite ist eine Ebene höher: die Verbindung zum INDI-**Server** selbst, und zu allen Geräten auf einmal.

## `connectIndi()`: mit dem Server verbinden, überall verwendet, wo ein Modul manuell (wieder) verbinden kann

Aufgerufen aus dem eigenen Konstruktor eines Moduls (wenn es eifrig verbinden möchte, unabhängig vom unten behandelten Flag `startup.indiatstart`) und aus Aktionshandlern, die einen manuellen Reconnect-Button verdrahten — `Guider` tut beides, ganz am Anfang seiner eigenen Init-Routine:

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

`Navigator`, `Allsky`, `Meteo`, `Parkmanager` und `Inspector` rufen es alle auf dieselbe Weise auf, jeweils direkt vor den Geräte-Aufrufen `connectDevice()`, die tatsächlich zuerst eine lebende Serververbindung brauchen.

## `connectAllDevices()`: alle registrierten Geräte auf einmal, eigenständig verwendet von Meteo

```cpp
// src/modules/meteo/meteo.cpp
giveMeAParms();
giveMeAnActions();
connectIndi();
connectAllDevices();
```

`Meteo` ruft beides direkt in seinem Konstruktor auf — kein Startup-Flag beteiligt, es möchte einfach immer alle Geräte verbunden haben, sobald es instanziiert wird.

## Der vollständig automatische Weg: die eigene Startkette von `onAfterInit()`

[Identität, Start und Plattenplatz]({{% relref "identity-and-lifecycle.de.md" %}}) behandelt `onAfterInit()` bereits als Überschreibungspunkt. Seine Standardimplementierung in `IndiModule` implementiert tatsächlich `indiatstart`/`devatstart`/`confsatstart` ([Mit einem Gerät verbinden]({{% relref "../indi-modules/connecting.de.md" %}})) — hier muss von einem Modul nichts aufgerufen werden, sie läuft bereits einmal für jedes Modul direkt nach der Konstruktion:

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

`connectIndiTimer()`, `OnAfterIndiConnectIndiTimer()` und `OnStartupConnectDevices()` sind nur deshalb als öffentliche Slots deklariert, weil Qts Timer-/Signal-Mechanik das verlangt — kein Core-Modul ruft eines der drei direkt auf, sie existieren rein als automatische Retry-/Startmechanik, die intern von `IndiModule` selbst verdrahtet wird.

{{% notice style="info" title="disconnectIndi(), disconnectAllDevices(), loadDevicesConfs() folgen dem Server-/Geräte-Aktionspaar" %}}
Diese drei (und der eigene generische Dispatch von `connectAllDevices()`) sind auch das, was `IndiModule` intern als Reaktion auf die Standard-Buttons `serveractions`/`devicesactions` aufruft (Server verbinden/trennen, alle Geräte verbinden/trennen/Konfiguration neu laden) — die Protokoll-Aktionen selbst, nicht etwas, das der eigene Code eines Moduls auf sich selbst aufruft. Der direkte Aufruf von `connectAllDevices()` durch `Meteo` oben ist die eine Ausnahme: ein Modul, das sich entscheidet, dieselbe Logik bedingungslos zur Konstruktionszeit auszuführen, völlig außerhalb dieses button-gesteuerten Pfads.
{{% /notice %}}
