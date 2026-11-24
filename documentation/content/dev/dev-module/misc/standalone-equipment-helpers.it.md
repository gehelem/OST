---
title: giveMeALocation/giveMeAnImage usati da soli
weight: 60
description: "I building block che defineMeAsXxx() raggruppa, chiamati direttamente quando un modulo ne vuole solo uno"
---

[Famiglie pronte all'uso]({{% relref "../indi-modules/families.it.md" %}}) mostra `defineMeAsImager()`/`defineMeAsNavigator()`/`defineMeAsPlanner()`, ognuno dei quali raggruppa in una volta diversi building block `giveMeAn...()` più piccoli (`giveMeAnOptic()`, `giveMeAnImage()`, `giveMeALocation()`, `giveMeATarget()`, `giveMeAnEquipment()`). Nel core oggi, `giveMeAnOptic()`, `giveMeATarget()` e `giveMeAnEquipment()` sono usati solo in questo modo, raggruppati — nessun modulo chiama direttamente nessuno dei tre. Due dei cinque, però, sono utili del tutto da soli, per un modulo che vuole solo quel singolo pezzo di UI a livello di equipaggiamento senza assumere l'intero ruolo che normalmente lo accompagna.

## `giveMeALocation()`: coordinate dell'osservatore, senza essere un `Navigator`

`defineMeAsNavigator()` include automaticamente questo, ma `Parkmanager` vuole la stessa proprietà `location` (latitudine/longitudine/elevazione, usata per calcolare l'altezza del sole per il proprio calendario) senza dichiararsi affatto un navigator:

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

## `giveMeAnImage()`: un'anteprima, senza il ruolo completo di imager

`defineMeAsImager()` include anche questo, insieme all'ottica e alla registrazione del device — `Stacker` vuole solo la coppia di anteprima `image`/`imgparms` (vedi [Acquisire un'immagine]({{% relref "../indi-modules/capture.it.md" %}})) per il proprio stack accumulato, del tutto indipendente da un qualsiasi singolo device di capture:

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
`IndiModule` dichiara anche un `createDeviceProperty()` di livello più basso, apparentemente pensato per permettere a un modulo di registrare una propria proprietà di selezione device personalizzata al di fuori dell'insieme `giveMeADevice()`/`giveMeAn...()` sopra. Non viene chiamato da nessuna parte nel core attuale — niente da mostrare qui, e nessuna pretesa su quanto funzioni bene in pratica.
{{% /notice %}}
