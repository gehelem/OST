---
title: Matematica dell'ottica — dimensione del pixel, campionamento, lunghezza focale
weight: 100
description: "getSampling() (pixel in secondi d'arco) e setFocalLengthAndDiameter(), usate in focus/guide/solve/capture"
---

## `getSampling()`: l'unica conversione di cui ha bisogno ogni misura basata sui pixel

Qualsiasi modulo che misura qualcosa in pixel (HFR di una stella, deriva, errore di centraggio) ne ha bisogno in secondi d'arco perché significhi qualcosa indipendentemente dalla combinazione camera/ottica in uso. `getSampling()` è quella conversione, chiamata da `Focus`, `Guider`, `Inspector`, `Navigator`, `Polar` e `Sequencer` allo stesso modo — di gran lunga l'helper più usato in tutto questo capitolo:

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

Internamente combina la dimensione del pixel e la configurazione ottica, e si rifiuta di indovinare per un modulo che non è effettivamente un imager:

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

`isImager()` qui è il lato di lettura di `defineMeAsImager()` ([Famiglie pronte all'uso]({{% relref "../indi-modules/families.it.md" %}})) — ogni modulo elencato sopra lo raggiunge tramite `defineMeAsFocuser()`/`defineMeAsGuider()`/`defineMeAsSequencer()`, che a loro volta raggruppano tutti `defineMeAsImager()`.

`getPixelSize(deviceName)` è il pezzo che legge effettivamente `CCD_PIXEL_SIZE` dal device — nessun modulo del core lo chiama direttamente, `getSampling()` è l'unico chiamante.

## `setFocalLengthAndDiameter()`: trasmettere i numeri dell'ottica al device

Alcuni driver (risolutori astrometrici, simulatori) hanno bisogno di conoscere essi stessi la lunghezza focale e l'apertura del telescopio, tramite il vettore standard `SCOPE_INFO`. `Navigator`, `Allsky` e `Inspector` lo chiamano tutti subito prima di qualsiasi cosa dipenda da un'ottica corretta, e abortiscono se fallisce:

```cpp
// src/modules/navigator/navigator.cpp
if (!setFocalLengthAndDiameter())
{
    setStateEvent(OST::Error, "error", "badopticparams", "Invalid optic parameters");
    ...
    return;
}
```

`Guider` chiama lo stesso overload senza argomenti incondizionatamente, con una ragione in una riga sul perché non possa essere saltato nemmeno fuori da un vero passo dipendente dall'ottica:

```cpp
// src/modules/guider/guider.cpp
setFocalLengthAndDiameter(); // Mandatory for simulators to work
```

La forma senza argomenti è una sottile comodità che legge `optic.fl`/`optic.diam`/`devices.camera` e delega a un secondo overload che li riceve esplicitamente — nessun modulo del core chiama quest'ultimo direttamente, ma è lì che avvengono il vero scambio `SCOPE_INFO` e la validazione (lunghezza focale/diametro entrambi `>= 1`):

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
