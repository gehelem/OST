---
title: Controlli manuali già pronti
weight: 60
description: "giveMeAFocuser(): rispecchiare le proprietà INDI grezze di un device come pannello già pronto, senza codice da scrivere"
---

Modulo di esempio: [`hellofocuscontrols`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellofocuscontrols).

{{% notice style="warning" title="Da non confondere con defineMeAsFocuser()" %}}
Nonostante il nome simile, questo non ha nulla a che fare con `defineMeAsFocuser()` di [Famiglie già pronte]({{% relref "families.it.md" %}}). Quella dichiara il ruolo/famiglia "focus" a livello OST (`parms`/`signals`/`actions`, utilizzabile come target master/slave o del sequencer). `giveMeAFocuser()` qui è un meccanismo completamente diverso, senza relazione: uno specchio generico delle **proprietà INDI grezze di controllo** del focheggiatore, per un pannello di controllo manuale. Un modulo può usare l'uno, l'altro, entrambi, o nessuno dei due — nessuno dei due richiede né implica l'altro.
{{% /notice %}}

## Una sola chiamata, tutto un pannello

```cpp
HelloFocusControls::HelloFocusControls(...)
    : IndiModule(...)
{
    giveMeAFocuser();
}
```

Questa sola riga registra da sé `devices`."focuser"` (`giveMeADevice()` sotto il cofano, nessuna chiamata separata necessaria) e fa entrare questo modulo nello specchio di un elenco fisso di proprietà INDI legate al focheggiatore — direzione, posizione assoluta/relativa, massimo, sync, abort, reverse, backlash (toggle + steps), velocità, timer — non appena appaiono sul focheggiatore connesso. Nulla altro da scrivere: `newProperty()`/`updateProperty()` proprie di `IndiModule` costruiscono e aggiornano questo specchio in modo generico, e `onExternalEventIndi()` (anch'essa già in `IndiModule`, prima del proprio `onExternalEvent()` del modulo nella [catena degli eventi]({{% relref "../basics/overview.it.md" %}})) rimanda ogni scrittura direttamente al device — nessuna dichiarazione JSON, nessun codice `onExternalEvent`, per nulla di tutto ciò.

`giveMeMountControls()` e `giveMeCameraControls()` seguono esattamente lo stesso principio per una montatura e una camera, ciascuna con il proprio elenco fisso di proprietà — vedi l'header di `IndiModule` per tutti e tre gli elenchi completi. `giveMeCameraControls()` è l'unica eccezione che **non** registra il proprio device: quasi tutti i moduli di imaging chiamano già `giveMeADevice("camera", ...)` per conto proprio, spesso con una propria etichetta.

{{% notice style="info" title="Le scritture evitano sendModNewSwitch()/Number() di proposito" %}}
Il reindirizzamento sopra parla con il device tramite l'API nativa di `INDI::BaseClient` (`dp.getSwitch()`/`getNumber()` + `sendNewSwitch()`/`sendNewNumber()`), non gli helper `sendModNewSwitch()`/`sendModNewNumber()` visti in [Agire sul device]({{% relref "device-actions.it.md" %}}): questi impongono la propria gestione dell'esclusività, il che cancellerebbe ogni altro elemento di una proprietà come `TELESCOPE_PARK` non appena uno viene disattivato — esattamente il tipo di scorciatoia "leggi, cambia uno solo, rimanda tutto il vettore" contro cui quel capitolo stesso avverte per una proprietà dove contano più elementi insieme.
{{% /notice %}}

## Bloccare il pannello durante una routine automatizzata

```cpp
void HelloFocusControls::onExternalEvent(OST::ExtEvent event)
{
    if (event.eltkey == "simulatebusy" && getBool(event.prpkey, event.eltkey))
    {
        disableFocusControls();
        // ... routine in corso ...
        enableFocusControls();
    }
}
```

`disableFocusControls()`/`enableFocusControls()` bloccano/sbloccano in sola lettura, sul lato client, tutte le proprietà di controllo del focheggiatore rispecchiate in una volta — non fanno nulla se `giveMeAFocuser()` non è mai stata chiamata, o se nessuna di queste proprietà esiste ancora. Il vero modulo core `Focus` le chiama attorno alle proprie sequenze di autofocus/loop, per lo stesso motivo per cui [Bloccare una proprietà durante un'operazione lunga]({{% relref "families.it.md" %}}) blocca `parms`: un clic manuale sul pannello sopra non deve interferire con una routine già in corso. `giveMeMountControls()`/`giveMeCameraControls()` hanno ciascuna la propria coppia `disable`/`enable`, indipendente da questa.
