---
title: Cosa configura requestCapture() per te
weight: 90
description: "La proprietà condivisa captureprogress e il watchdog di timeout dell'esposizione, interamente automatici"
---

[Acquisire un'immagine]({{% relref "../indi-modules/capture.it.md" %}}) tratta `requestCapture()` stesso. Questa pagina parla di qualcosa che arriva in dotazione gratuitamente con esso, senza nulla da chiamare: una barra di avanzamento di esposizione generica e un watchdog di timeout, condivisi da ogni modulo imager invece che ognuno si costruisca il proprio a mano.

## `captureprogress`: creata in modo pigro, alla prima capture

La prima volta che `requestCapture()` viene eseguito su un dato modulo, crea una proprietà dedicata `captureprogress` se non ne esiste già una — stesso stile di creazione pigra di [Creare proprietà dinamicamente]({{% relref "../basics/dynamic.it.md" %}}):

```cpp
// libs/indimodule.cpp, requestCapture()
// Issue #276: shared exposure progress, generic across every imager
// module instead of each one hand-rolling its own (Sequencer still
// keeps its own sequence-wide one on top of this, see newExp()). Its
// own property, not an element on "image" - that one also carries
// the actual jpeg, and the frontend reloads the image on every
// update to the property it belongs to, so a per-frame progress tick
// was making the preview flicker on every update.
if (!getStore().contains("captureprogress"))
{
    OST::PropertyMulti* dynprop = new OST::PropertyMulti("captureprogress", "Capture progress", OST::ReadOnly,
            "Control", "", "000Control2225", false, false);
    createProperty(dynprop);
}
```

È una proprietà a sé proprio perché *non* sia un elemento su `image` — il commento spiega perché: il frontend ricarica l'anteprima a ogni aggiornamento della proprietà che la trasporta, quindi far avanzare il progresso sulla stessa proprietà del jpeg stesso farebbe sfarfallare l'anteprima a ogni tick.

## Il watchdog: `CCD_EXPOSURE` per il progresso, `CCD1` per azzerarlo, un timer in mezzo

Guidato interamente da `IndiModule::updateProperty()` — il valore di `CCD_EXPOSURE` guida la percentuale e l'etichetta di `exposureprogress` mentre un'esposizione è in corso; `CCD1` (l'arrivo del BLOB dell'immagine) ferma il timer e riporta tutto a idle; se nessuno dei due avviene prima della durata dell'esposizione più un margine di 5 secondi, il timer scatena un timeout che segnala un errore e azzera la barra:

```cpp
// libs/indimodule.cpp
// Issue #276 - CCD1 never arrived within exposure duration + 5s margin.
void IndiModule::onCaptureTimeout()
{
    logError("%1 - exposure timeout on %2", {QString("requestCapture"), mCaptureDeviceName});
    getEltPrg("captureprogress", "exposureprogress")->setPrgValue(0.0, false);
    getEltPrg("captureprogress", "exposureprogress")->setDynLabel("Timeout", true);
    setStateEvent(OST::Error, "timeout", "capturetimeout", "exposure timeout");
}
```

Niente di tutto questo — `onCaptureTimeout()`, `abortCapture()`, `formatCaptureDuration()` — è chiamabile da un modulo: tutti e tre sono privati. Qui non c'è davvero nulla da chiamare; l'unica cosa che un autore di modulo deve sapere è l'unico modo per perderlo per sbaglio.

## L'unico modo per perderlo: sovrascrivere `updateProperty()` senza richiamare il parent

[Il selettore di device e i vettori INDI standard]({{% relref "../indi-modules/_index.it.md" %}}) segnala già `updateProperty()` come l'unico callback che un modulo sovrascrive direttamente (invece di `onUpdateProperty()`) quando ha bisogno di un accesso più precoce — una capture BLOB è il caso principale. Dimenticare di richiamare il parent fa perdere sia l'aggiornamento della LOV `devices.*` *sia* questo watchdog, poiché entrambi vivono nello stesso metodo di base. `Dofassistant` enuncia entrambi i motivi in una volta, esattamente dove lo sovrascrive:

```cpp
// src/modules/dofassistant/dofassistant.cpp
void Dofassistant::updateProperty(INDI::Property property)
{
    // Chain up: IndiModule::updateProperty() refreshes devices.*'s own LOV
    // on a CONNECTION change, and runs the shared captureprogress/timeout
    // watchdog (issue #276) - skipping this silently loses both.
    IndiModule::updateProperty(property);
    ...
```
