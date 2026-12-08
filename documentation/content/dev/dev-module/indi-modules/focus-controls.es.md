---
title: Controles manuales ya hechos
weight: 60
description: "giveMeAFocuser(): reflejo de las propiedades INDI brutas de un dispositivo como panel listo para usar, sin código que escribir"
---

Módulo de ejemplo: [`hellofocuscontrols`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellofocuscontrols).

{{% notice style="warning" title="No confundir con defineMeAsFocuser()" %}}
A pesar del nombre parecido, esto no tiene nada que ver con `defineMeAsFocuser()` de [Familias ya hechas]({{% relref "families.es.md" %}}). Esa declara el rol/familia "focus" a nivel OST (`parms`/`signals`/`actions`, utilizable como objetivo master/slave o de secuenciador). `giveMeAFocuser()` aquí es un mecanismo completamente distinto, sin relación: un reflejo genérico de las **propiedades INDI brutas de control** del enfocador, para un panel de control manual. Un módulo puede usar uno, otro, ambos, o ninguno — nada en uno requiere ni implica el otro.
{{% /notice %}}

## Una sola llamada, todo un panel

```cpp
HelloFocusControls::HelloFocusControls(...)
    : IndiModule(...)
{
    giveMeAFocuser();
}
```

Esa única línea registra ella misma `devices`."focuser"` (`giveMeADevice()` por debajo, sin llamada aparte necesaria) y hace que este módulo entre en el reflejo de una lista fija de propiedades INDI relacionadas con el enfocador — dirección, posición absoluta/relativa, máximo, sync, abort, reverse, backlash (toggle + steps), velocidad, timer — en cuanto aparecen en el enfocador conectado. Nada más que escribir: `newProperty()`/`updateProperty()` propios de `IndiModule` construyen y refrescan ese reflejo de forma genérica, y `onExternalEventIndi()` (también ya presente en `IndiModule`, antes del propio `onExternalEvent()` del módulo en la [cadena de eventos]({{% relref "../basics/overview.es.md" %}})) reenvía cada escritura directamente al dispositivo — sin declaración JSON, sin código `onExternalEvent`, para nada de esto.

`giveMeMountControls()` y `giveMeCameraControls()` siguen exactamente el mismo principio para una montura y una cámara, cada una con su propia lista fija de propiedades — ver la cabecera de `IndiModule` para las tres listas completas. `giveMeCameraControls()` es la única excepción que **no** registra su propio dispositivo: casi todos los módulos de imagen ya llaman a `giveMeADevice("camera", ...)` por su cuenta, a menudo bajo su propia etiqueta.

{{% notice style="info" title="Las escrituras evitan sendModNewSwitch()/Number() a propósito" %}}
El reenvío anterior habla con el dispositivo mediante la API nativa de `INDI::BaseClient` (`dp.getSwitch()`/`getNumber()` + `sendNewSwitch()`/`sendNewNumber()`), no los helpers `sendModNewSwitch()`/`sendModNewNumber()` vistos en [Actuar sobre el dispositivo]({{% relref "device-actions.es.md" %}}): esos imponen su propia gestión de exclusividad, lo que borraría cualquier otro elemento de una propiedad como `TELESCOPE_PARK` en cuanto se desactiva uno — justo el tipo de atajo "leer, cambiar uno solo, reenviar todo el vector" contra el que advierte ese capítulo para una propiedad donde importan varios elementos a la vez.
{{% /notice %}}

## Bloquear el panel durante una rutina automatizada

```cpp
void HelloFocusControls::onExternalEvent(OST::ExtEvent event)
{
    if (event.eltkey == "simulatebusy" && getBool(event.prpkey, event.eltkey))
    {
        disableFocusControls();
        // ... rutina en curso ...
        enableFocusControls();
    }
}
```

`disableFocusControls()`/`enableFocusControls()` bloquean/desbloquean como solo lectura, del lado del cliente, todas las propiedades de control del enfocador reflejadas a la vez — no hacen nada si `giveMeAFocuser()` nunca se llamó, o si ninguna de estas propiedades existe todavía. El módulo real del core `Focus` las llama alrededor de sus propias secuencias de autofocus/loop, por la misma razón que [Bloquear una propiedad durante una operación larga]({{% relref "families.es.md" %}}) bloquea `parms`: un clic manual en el panel de arriba no debe interferir con una rutina ya en marcha. `giveMeMountControls()`/`giveMeCameraControls()` tienen cada una su propio par `disable`/`enable`, independiente de este.
