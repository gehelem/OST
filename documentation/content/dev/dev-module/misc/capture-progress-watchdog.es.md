---
title: Lo que requestCapture() monta por ti
weight: 90
description: "La propiedad compartida captureprogress y el watchdog de timeout de exposición, enteramente automáticos"
---

[Capturar una imagen]({{% relref "../indi-modules/capture.es.md" %}}) cubre `requestCapture()` en sí misma. Esta página trata algo que viene incluido gratis con ella, sin nada que llamar: una barra de progreso de exposición y un watchdog de timeout genéricos, compartidos por todo módulo imager en lugar de que cada uno se fabrique el suyo propio.

## `captureprogress`: creada de forma perezosa, en la primera captura

La primera vez que `requestCapture()` se ejecuta sobre un módulo dado, crea una propiedad dedicada `captureprogress` si todavía no existe — el mismo estilo de creación perezosa que [Crear propiedades dinámicamente]({{% relref "../basics/dynamic.es.md" %}}):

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

Es una propiedad propia específicamente para *no* ser un elemento de `image` — el comentario explica por qué: el frontend recarga la previsualización en cada actualización a la propiedad que la lleve, así que marcar el progreso en la misma propiedad que el propio jpeg haría parpadear la previsualización en cada tic.

## El watchdog: `CCD_EXPOSURE` para el progreso, `CCD1` para limpiarlo, un timer en medio

Enteramente gobernado desde `IndiModule::updateProperty()` — el propio valor de `CCD_EXPOSURE` gobierna el porcentaje y la etiqueta de `exposureprogress` mientras hay una exposición en curso; `CCD1` (la llegada del BLOB de imagen) detiene el timer y lo vuelve a poner en reposo; si ninguno de los dos ocurre antes del tiempo de exposición más un margen de 5 segundos, el timer dispara un timeout que informa de un error y resetea la barra:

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

Nada de esto — `onCaptureTimeout()`, `abortCapture()`, `formatCaptureDuration()` — es invocable por un módulo: los tres son privados. Aquí realmente no hay nada que llamar; lo único que el autor de un módulo necesita saber es la única forma de perderlo por accidente.

## La única forma de perderlo: sobrecargar `updateProperty()` sin encadenar hacia arriba

[El selector de device y los vectores INDI estándar]({{% relref "../indi-modules/_index.es.md" %}}) ya señala a `updateProperty()` como el único callback que un módulo sobrecarga directamente (en lugar de `onUpdateProperty()`) cuando necesita acceso más temprano — una captura de BLOB es el caso principal. Olvidar encadenar hacia arriba pierde el refresco del LOV de `devices.*` *y* este watchdog, ya que ambos viven en el mismo método base. `Dofassistant` deja claras ambas razones a la vez, justo donde lo sobrecarga:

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
