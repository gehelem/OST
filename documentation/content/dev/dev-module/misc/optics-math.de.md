---
title: Optik-Mathematik — Pixelgröße, Sampling, Brennweite
weight: 100
description: "getSampling() (Pixel in Bogensekunden) und setFocalLengthAndDiameter(), verwendet in Focus/Guide/Solve/Capture"
---

## `getSampling()`: die eine Umrechnung, die jede pixelbasierte Messung braucht

Jedes Modul, das etwas in Pixeln misst (Stern-HFR, Drift, Zentrierfehler), braucht es in Bogensekunden, um unabhängig von der verwendeten Kamera-/Optik-Kombination etwas zu bedeuten. `getSampling()` ist diese Umrechnung, aufgerufen von `Focus`, `Guider`, `Inspector`, `Navigator`, `Polar` und `Sequencer` gleichermaßen — bei weitem das meistgenutzte Hilfsmittel in diesem ganzen Kapitel:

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

Intern kombiniert es Pixelgröße und optischen Aufbau und verweigert das Raten für ein Modul, das gar nicht wirklich ein Imager ist:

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

`isImager()` ist hier die Leseseite von `defineMeAsImager()` ([Fertige Familien]({{% relref "../indi-modules/families.de.md" %}})) — jedes oben genannte Modul erreicht es über `defineMeAsFocuser()`/`defineMeAsGuider()`/`defineMeAsSequencer()`, die alle wiederum `defineMeAsImager()` bündeln.

`getPixelSize(deviceName)` ist der Teil, der tatsächlich `CCD_PIXEL_SIZE` vom Gerät liest — kein Core-Modul ruft es direkt auf, `getSampling()` ist der einzige Aufrufer.

## `setFocalLengthAndDiameter()`: die Zahlen der Optik an das Gerät übergeben

Manche Treiber (Plate-Solver, Simulatoren) müssen selbst Brennweite und Öffnung des Teleskops kennen, über den Standardvektor `SCOPE_INFO`. `Navigator`, `Allsky` und `Inspector` rufen es alle direkt vor allem auf, was von korrekter Optik abhängt, und brechen ab, falls es fehlschlägt:

```cpp
// src/modules/navigator/navigator.cpp
if (!setFocalLengthAndDiameter())
{
    setStateEvent(OST::Error, "error", "badopticparams", "Invalid optic parameters");
    ...
    return;
}
```

`Guider` ruft dieselbe Überladung ohne Argumente unbedingt auf, mit einer einzeiligen Begründung, warum man es nicht auslassen kann, selbst außerhalb eines wirklich optikabhängigen Schritts:

```cpp
// src/modules/guider/guider.cpp
setFocalLengthAndDiameter(); // Mandatory for simulators to work
```

Die Form ohne Argumente ist eine dünne Komfortfunktion, die `optic.fl`/`optic.diam`/`devices.camera` liest und an eine zweite Überladung delegiert, die diese explizit entgegennimmt — kein Core-Modul ruft diese direkt auf, aber dort passiert der eigentliche `SCOPE_INFO`-Roundtrip und die Validierung (Brennweite/Durchmesser müssen jeweils `>= 1` sein):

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
