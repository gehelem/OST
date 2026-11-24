---
title: Connessione al server contro connessione al device
weight: 130
description: "connectIndi(), connectAllDevices(), e la catena di avvio interamente automatica onAfterInit()"
---

[Connettersi a un device]({{% relref "../indi-modules/connecting.it.md" %}}) tratta `connectDevice()` — un device specifico. Questa pagina è un livello più su: connettersi al **server** INDI stesso, e a ogni device in una volta.

## `connectIndi()`: connettersi al server, usato ovunque un modulo possa (ri)connettersi manualmente

Chiamato dal costruttore proprio di un modulo (quando vuole connettersi in modo eager, indipendentemente dal flag `startup.indiatstart` trattato più sotto) e dagli handler di azione che collegano un pulsante di riconnessione manuale — `Guider` fa entrambe le cose, proprio in testa alla propria routine di init:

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

`Navigator`, `Allsky`, `Meteo`, `Parkmanager` e `Inspector` lo chiamano tutti allo stesso modo, ognuno subito prima delle chiamate `connectDevice()` a livello di device che hanno effettivamente bisogno prima di una connessione al server attiva.

## `connectAllDevices()`: ogni device registrato in una volta, usato in modo autonomo da Meteo

```cpp
// src/modules/meteo/meteo.cpp
giveMeAParms();
giveMeAnActions();
connectIndi();
connectAllDevices();
```

`Meteo` chiama entrambi direttamente nel proprio costruttore — nessun flag di avvio coinvolto, vuole semplicemente sempre che ogni device sia connesso appena viene istanziato.

## Il percorso interamente automatico: la catena di avvio propria di `onAfterInit()`

[Identità, avvio e spazio su disco]({{% relref "identity-and-lifecycle.it.md" %}}) tratta già `onAfterInit()` come punto di sovrascrittura. La sua implementazione `IndiModule` di default è ciò che implementa effettivamente `indiatstart`/`devatstart`/`confsatstart` ([Connettersi a un device]({{% relref "../indi-modules/connecting.it.md" %}})) — qui non c'è nulla che un modulo debba chiamare, viene già eseguita una volta per ogni modulo subito dopo la costruzione:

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

`connectIndiTimer()`, `OnAfterIndiConnectIndiTimer()` e `OnStartupConnectDevices()` sono dichiarati come slot pubblici solo perché il meccanismo di timer/segnale di Qt lo richiede — nessun modulo del core chiama direttamente nessuno dei tre, esistono puramente come il meccanismo automatico di retry/avvio collegato internamente da `IndiModule` stesso.

{{% notice style="info" title="disconnectIndi(), disconnectAllDevices(), loadDevicesConfs() seguono la coppia di azioni server/device" %}}
Questi tre (e il dispatch generico proprio di `connectAllDevices()`) sono anche ciò che `IndiModule` chiama internamente in risposta ai pulsanti standard `serveractions`/`devicesactions` (connetti/disconnetti server, connetti/disconnetti/ricarica-config tutti i device) — le azioni a livello di protocollo stesse, non qualcosa che il codice proprio di un modulo chiama su se stesso. La chiamata diretta `connectAllDevices()` di `Meteo` sopra è l'unica eccezione: un modulo che scelga di eseguire la stessa logica incondizionatamente al momento della costruzione, interamente fuori da quel percorso guidato da pulsante.
{{% /notice %}}
