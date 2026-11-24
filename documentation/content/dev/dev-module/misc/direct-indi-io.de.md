---
title: Einen INDI-Switch lesen, ohne ihn zu spiegeln
weight: 80
description: "getModSwitch für einen einmaligen Lesevorgang, wenn eine volle gespiegelte Property übertrieben wäre"
---

[Eine Geräte-Property spiegeln]({{% relref "../indi-modules/mirroring.de.md" %}}) und die [Tabelle der Standard-INDI-Vektoren]({{% relref "../indi-modules/_index.de.md" %}}) behandeln den zweiseitigen, stets synchron gehaltenen Fall. Manchmal muss ein Modul einfach nur ein einzelnes Switch-Element einmalig synchron lesen, ohne eine Property zu deklarieren, um es dauerhaft zu verfolgen.

## `getModSwitch()`: ein einmaliger Lesevorgang, von Natur aus optional und nicht fatal

`Guider` und `Polar` lesen beide auf diese Weise die Pier-Seite des Mounts — ein Wert, der für ein optionales Feature wichtig ist, keine ganze gespiegelte Property wert, und dessen Fehlen (ein Gabel- oder Alt-Az-Mount zeigt ihn gar nicht an) nicht den Rest der Initialisierung blockieren darf:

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

`Polar` liest denselben Vektor, auf dieselbe Weise, aus demselben Grund. In beiden Fällen ist das Muster dasselbe wie bei `getModNumber()` ([Der Geräteauswahl und Standard-INDI-Vektoren]({{% relref "../indi-modules/_index.de.md" %}})): eine Referenz übergeben, den `bool`-Rückgabewert prüfen, bei einem Fehlschlag weitermachen, statt eine fehlende optionale Property als Fehler zu behandeln.

{{% notice style="info" title="sendModNewText(), getModText(), setCaptureFormat() haben noch keine echte Verwendung" %}}
`IndiModule` deklariert diese neben `sendModNewSwitch()`/`sendModNewNumber()`/`getModNumber()`/`getModSwitch()` — dieselbe Text-/Switch-/Number-Vektor-Symmetrie —, aber kein Core-Modul ruft heute eines der drei auf.
{{% /notice %}}
