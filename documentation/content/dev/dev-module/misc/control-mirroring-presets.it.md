---
title: Mirror di controllo pronti all'uso per montatura/focheggiatore/camera
weight: 70
description: "giveMeMountControls/giveMeAFocuser/giveMeCameraControls, e la loro disattivazione mentre una routine automatizzata è in corso"
---

[Rispecchiare una proprietà di un device]({{% relref "../indi-modules/mirroring.it.md" %}}) mostra il meccanismo di mirroring bidirezionale fatto a mano per una proprietà. Per tre ruoli di device ben noti, `IndiModule` offre un bundle pronto all'uso che rispecchia tutto in una volta un intero insieme noto di vettori INDI standard — nessuna dichiarazione di proprietà necessaria lato modulo, vengono creati al volo appena le proprietà INDI corrispondenti compaiono effettivamente.

## `giveMeMountControls()`: direzione, park/unpark, home, velocità di slew, abort

```cpp
// src/modules/navigator/navigator.cpp / src/modules/parkmanager/parkmanager.cpp
giveMeMountControls();
```

Entrambi lo chiamano direttamente — non richiede prima `giveMeADevice("mount", ...)`, né alcun ruolo particolare dichiarato.

Un modulo che esegue una propria routine di montatura automatizzata disattiva i controlli rispecchiati per la sua durata, così un clic manuale dal pannello frontend non può entrare in conflitto con uno slew in corso — per poi riattivarli a ogni percorso di uscita (successo, fallimento, abort allo stesso modo). Il loop di centraggio di `Navigator` è l'esempio reale:

```cpp
// src/modules/navigator/navigator.cpp, "gototarget" handler
disableMountControls();
convertSelection();
...
slewToSelection();
```

```cpp
// src/modules/navigator/navigator.cpp, "abortnavigator" handler
releaseSolver();
...
enableMountControls();
```

`enableMountControls()` ricompare a ognuno dei punti di completamento della routine stessa (successo della risoluzione, fallimento della risoluzione, errore del device, centraggio terminato) — non solo all'abort esplicito mostrato sopra.

## `giveMeAFocuser()`: direzione, posizione, backlash, velocità, inversione

```cpp
// src/modules/focus/focus.cpp, src/modules/inspector/inspector.cpp
giveMeAFocuser();
```

Indipendente da `defineMeAsFocuser()` ([Famiglie pronte all'uso]({{% relref "../indi-modules/families.it.md" %}})) — `Focus` stesso chiama entrambi, ma `Inspector` chiama `giveMeAFocuser()` da solo, senza alcun ruolo di focuser dichiarato, puramente per permettere alla propria UI assistente di collimazione di pilotare direttamente il focheggiatore.

Stesso schema di disattivazione/riattivazione attorno alla routine della montatura, questa volta a protezione del proprio sweep di autofocus di `Focus`:

```cpp
// src/modules/focus/focus.cpp, startCoarse()
// Issue #284 - a manual click on the focuser controls panel while
// this routine is in flight would fight its own focuser moves.
// startLoop() deliberately does NOT do this - manually nudging the
// focuser while a loop runs is the whole point of that mode.
disableFocusControls();
```

`enableFocusControls()` viene richiamato a ogni percorso di uscita dallo sweep (successo, un fallimento di lettura intercettato presto, abort) — incluso dentro la gestione dell'abort di `startLoop()` stesso, anche se `startLoop()` stesso non li disattiva mai in primo luogo (il commento sopra spiega perché: spostare manualmente il focheggiatore *durante* un loop è esattamente lo scopo di quella modalità).

## `giveMeCameraControls()`: temperatura/raffreddamento, binning, ROI del frame, controlli del produttore

```cpp
// src/modules/inspector/inspector.cpp
giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
giveMeCameraControls();
giveMeAFocuser();
```

`Inspector` è oggi l'unico modulo del core a esercitare questo, dichiarando prima il proprio device camera (a differenza dei mirror di montatura/focheggiatore, questo non chiama `giveMeADevice()` per te).

{{% notice style="info" title="disableCameraControls()/enableCameraControls() non hanno ancora un uso reale" %}}
Esistono, con la stessa firma e lo stesso intento della coppia montatura/focheggiatore sopra, ma nessun modulo del core chiama oggi nessuno dei due — `Inspector` non esegue mai una routine automatizzata che richieda di bloccare i propri controlli della camera da un clic manuale.
{{% /notice %}}
