---
title: Leer un switch INDI sin hacerle espejo
weight: 80
description: "getModSwitch para una lectura puntual, cuando una propiedad en espejo completa sería excesiva"
---

[Hacer espejo de una propiedad de device]({{% relref "../indi-modules/mirroring.es.md" %}}) y la [tabla de vectores INDI estándar]({{% relref "../indi-modules/_index.es.md" %}}) cubren el caso bidireccional, siempre sincronizado. A veces un módulo solo necesita leer un elemento de switch una vez, de forma síncrona, sin declarar una propiedad para seguirlo continuamente.

## `getModSwitch()`: una lectura puntual, opcional y no fatal por diseño

`Guider` y `Polar` leen así el lado del pier de la montura — un valor que importa para una única función opcional, que no merece toda una propiedad en espejo, y cuya ausencia (una montura de horquilla/alt-az no lo expone en absoluto) no debe bloquear el resto de la inicialización:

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

`Polar` lee exactamente el mismo vector, de la misma forma, por la misma razón. En ambos casos el patrón es el mismo que `getModNumber()` ([El selector de device y los vectores INDI estándar]({{% relref "../indi-modules/_index.es.md" %}})): pasar una referencia, comprobar el `bool` devuelto, seguir adelante si falla en lugar de tratar una propiedad opcional ausente como un error.

{{% notice style="info" title="sendModNewText(), getModText(), setCaptureFormat() todavía no tienen un uso real" %}}
`IndiModule` declara estos junto a `sendModNewSwitch()`/`sendModNewNumber()`/`getModNumber()`/`getModSwitch()` — la misma simetría texto/switch/número de vector — pero ningún módulo del core llama hoy a ninguno de los tres.
{{% /notice %}}
