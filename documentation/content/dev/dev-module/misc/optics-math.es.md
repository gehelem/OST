---
title: Matemáticas de óptica — tamaño de píxel, muestreo, distancia focal
weight: 100
description: "getSampling() (de píxeles a arcosegundos) y setFocalLengthAndDiameter(), usados en foco/guiado/resolución/captura"
---

## `getSampling()`: la única conversión que necesita toda medida basada en píxeles

Cualquier módulo que mida algo en píxeles (HFR de estrella, deriva, error de centrado) lo necesita en arcosegundos para que signifique algo independiente de la combinación cámara/óptica en uso. `getSampling()` es esa conversión, llamada desde `Focus`, `Guider`, `Inspector`, `Navigator`, `Polar` y `Sequencer` por igual — con diferencia el helper más usado de todo este capítulo:

```cpp
// src/modules/guider/guider.cpp
_dRAvector.push_back(_driftRA * getSampling());
_dDEvector.push_back(_driftDE * getSampling());
```

```cpp
// src/modules/focus/focus.cpp
onLoopFrameMeasured(_solver.HFRavg * getSampling());
```

```cpp
// src/modules/sequencer/sequencer.cpp, OnSucessSEP()
double ech = getSampling();
dta.HFRavg = _solver.HFRavg * ech;
```

Internamente combina el tamaño de píxel y la configuración óptica, y se niega a adivinar para un módulo que no sea realmente un imager:

```cpp
// libs/indimodule.cpp
double IndiModule::getSampling()
{
    if (!isImager())
    {
        logWarning("%1 - module is not defined as an imager - defaults to 1", {QString("getSampling")});
        return 1;
    }
    return 206 * getPixelSize(getString("devices", "camera")) / (getFloat("optic", "fl") * getFloat("optic", "red"));
}
```

`isImager()` aquí es el lado de lectura de `defineMeAsImager()` ([Familias ya hechas]({{% relref "../indi-modules/families.es.md" %}})) — todo módulo listado arriba llega a él a través de `defineMeAsFocuser()`/`defineMeAsGuider()`/`defineMeAsSequencer()`, que a su vez agrupan todos `defineMeAsImager()`.

`getPixelSize(deviceName)` es la pieza que realmente lee `CCD_PIXEL_SIZE` del device — ningún módulo del core la llama directamente, `getSampling()` es su único invocador.

## `setFocalLengthAndDiameter()`: empujar los números de la óptica al device

Algunos drivers (resolutores de placa, simuladores) necesitan conocer ellos mismos la distancia focal y la apertura del telescopio, a través del vector estándar `SCOPE_INFO`. `Navigator`, `Allsky` e `Inspector` la llaman todos justo antes de cualquier cosa que dependa de una óptica correcta, y abortan si falla:

```cpp
// src/modules/navigator/navigator.cpp
if (!setFocalLengthAndDiameter())
{
    setStateEvent(OST::Error, "error", "badopticparams", "Invalid optic parameters");
    ...
    return;
}
```

`Guider` llama a la misma sobrecarga sin argumentos de forma incondicional, con una razón de una línea de por qué no se puede omitir ni siquiera fuera de un paso real dependiente de la óptica:

```cpp
// src/modules/guider/guider.cpp
setFocalLengthAndDiameter(); // Mandatory for simulators to work
```

La forma sin argumentos es una comodidad fina que lee `optic.fl`/`optic.diam`/`devices.camera` y delega en una segunda sobrecarga que los recibe explícitamente — ningún módulo del core llama a esa directamente, pero es donde ocurren realmente el ida y vuelta de `SCOPE_INFO` y la validación (distancia focal/diámetro ambos `>= 1`):

```cpp
// libs/indimodule.cpp
bool IndiModule::setFocalLengthAndDiameter()
{
    double fl = getFloat("optic", "fl");
    double diam = getFloat("optic", "diam");
    QString dev = getString("devices", "camera");
    return setFocalLengthAndDiameter(dev, fl, diam);
}
```
