---
title: Leggere uno switch INDI senza rispecchiarlo
weight: 80
description: "getModSwitch per una lettura una tantum, quando una proprietà completamente rispecchiata sarebbe eccessiva"
---

[Rispecchiare una proprietà di un device]({{% relref "../indi-modules/mirroring.it.md" %}}) e la [tabella dei vettori INDI standard]({{% relref "../indi-modules/_index.it.md" %}}) trattano il caso bidirezionale, sempre mantenuto sincronizzato. A volte un modulo deve solo leggere una volta, in modo sincrono, un elemento switch, senza dichiarare una proprietà per tenerlo traccia in continuo.

## `getModSwitch()`: una lettura una tantum, opzionale e non fatale per progetto

`Guider` e `Polar` leggono entrambi in questo modo il lato del piede della montatura (pier side) — un valore che conta per una funzionalità opzionale, non abbastanza importante da meritare un'intera proprietà rispecchiata, e la cui assenza (una montatura a forcella/alt-az non la espone affatto) non deve bloccare il resto dell'inizializzazione:

```cpp
// src/modules/guider/guider.cpp
// Get pier side (West or East of pier). Optional: only the
// enablepiersidereverse feature uses it (off by default), and fork / alt-az
// mounts don't expose TELESCOPE_PIER_SIDE. A read failure is not fatal -
// keep the previous value and carry on (do NOT hang init here).
if (!getModSwitch(getString("devices", "guider"), "TELESCOPE_PIER_SIDE", "PIER_WEST", _mountPointingWest))
{
    logWarning("Could not read mount pier side - pier-side reversal disabled for this session");
}
```

`Polar` legge esattamente lo stesso vettore, nello stesso modo, per lo stesso motivo. In entrambi i casi lo schema è lo stesso di `getModNumber()` ([Il selettore di device e i vettori INDI standard]({{% relref "../indi-modules/_index.it.md" %}})): passare un riferimento, controllare il valore di ritorno `bool`, continuare in caso di fallimento piuttosto che trattare una proprietà opzionale assente come un errore.

{{% notice style="info" title="sendModNewText(), getModText(), setCaptureFormat() non hanno ancora un uso reale" %}}
`IndiModule` dichiara questi insieme a `sendModNewSwitch()`/`sendModNewNumber()`/`getModNumber()`/`getModSwitch()` — stessa simmetria testo/switch/numero-vettore — ma nessun modulo del core chiama oggi nessuno dei tre.
{{% /notice %}}
