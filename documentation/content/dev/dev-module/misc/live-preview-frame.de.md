---
title: Ein Live-Vorschaubild bereitstellen
weight: 110
description: "_image, currentImage(), loadImageFromBlob/loadImageFromFits, onStretchModeChanged/refreshPreview und atomicSaveJpeg"
---

Jedes Imager-Modul ([Ein Bild aufnehmen]({{% relref "../indi-modules/capture.de.md" %}})) leitet am Ende dieselbe kleine Kette neu her: Ein Frame kommt an, wird in einen Arbeitspuffer geladen, und ein Vorschau-JPEG wird für das Frontend geschrieben, um es anzuzeigen. `IndiModule` liefert die Bausteine; diese Seite handelt davon, sie sicher zu verwenden.

## `_image`: der eine feste Frame des Moduls — nie direkt lesen

`_image` ist ein `QSharedPointer<fileio>`, der jedes Mal neu zugewiesen wird, wenn ein neues BLOB oder eine neue FITS-Datei geladen wird. Die Falle: Ein BLOB trifft ein (und `_image` wird neu zugewiesen) im eigenen INDI-Client-Thread des Moduls, völlig unabhängig davon, was die Analyse eines vorherigen Frames noch in einem anderen Thread tut. `Inspector` ist genau darauf live gestoßen, zweimal, in zwei verschiedenen Funktionen:

```cpp
// src/modules/inspector/inspector.cpp, refreshPreview()
// A local snapshot, not _image itself: newBLOB()'s own
// loadImageFromBlob() can reassign _image to the next frame at any
// time from the module's INDI client thread - confirmed live,
// crashed on an empty histogram read from a frame this function had
// already moved past _image's own replacement.
QSharedPointer<fileio> img = currentImage();
```

```cpp
// src/modules/inspector/inspector.cpp, analyzeFrame()
// A local snapshot, not _image itself: newBLOB()'s own
// loadImageFromBlob() runs on the module's INDI client thread and can
// reassign _image to the next frame at any time (confirmed live:
// crashed reading a histogram never computed for a frame this
// function had already moved past).
QSharedPointer<fileio> img = currentImage();
```

Die Regel, die sich daraus ergibt: **`_image` nie aus Code lesen, der einen einzigen synchronen Aufruf überlebt** — alles, was später in einem Callback weiterläuft (ein Abschlusssignal von StellarSolver, ein asynchrones Speichern). `currentImage()` einmal aufrufen, dessen *zurückgegebenen* Snapshot so lange behalten, wie der Frame benötigt wird, und für den Rest der Funktion diesen lesen statt `_image`.

## `loadImageFromBlob()`/`loadImageFromFits()`: der einzig vorgesehene Weg, `_image` zuzuweisen

Beide wenden `imgparms.stretch` automatisch an und akzeptieren einen `afterLoad`-Callback, der ausgeführt wird, bevor die interne Sperre freigegeben wird — der natürliche Ort, um `refreshPreview()` aufzurufen oder Statistiken zu berechnen:

```cpp
// src/modules/dofassistant/dofassistant.cpp, newBLOB()
loadImageFromBlob(b, 64, [this]()
{
    getProperty("image")->setState(OST::Ok, true);
    refreshPreview();
});
```

`loadImageFromFits()` ist dieselbe Idee, ausgehend von einer bereits auf der Platte liegenden Datei — `Inspector` nutzt es, um dem Benutzer zu erlauben, einen früher gespeicherten Frame erneut zu öffnen:

```cpp
// src/modules/inspector/inspector.cpp
bool ok = withinWebroot && loadImageFromFits(canonicalRequested, [this]()
{
    ...
});
```

## `refreshPreview()`: überschreiben, um die eigene Vorschau neu zu zeichnen

Standardmäßig ein No-op — überschreiben, um die Vorschau (schlicht oder mit Overlay) aus dem, was `currentImage()` gerade jetzt zurückgibt, neu zu zeichnen und zu veröffentlichen. Die Version von `Navigator` kommt der minimalen Form sehr nahe, die jeder Imager wiederholt:

```cpp
// src/modules/navigator/navigator.cpp
void Navigator::refreshPreview()
{
    QSharedPointer<fileio> img = currentImage();
    if (!img)
        return;

    QImage rawImage = img->getRawQImage();
    QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
    im.setColorTable(rawImage.colorTable());
    int quality = getInt("imgparms", "jpegquality");
    atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);
    OST::ImgData dta = img->ImgStats();
    dta.mUrlJpeg = getModuleName() + ".jpeg";
    ...
}
```

Die eigene Version von `Inspector` zeichnet auf demselben Grundmuster zusätzlich ein ROI-Overlay vor dem Speichern — das Overlay ist rein kosmetisch, auf einer Kopie gezeichnet, nie auf dem Puffer, den eine Analyse tatsächlich liest.

## `onStretchModeChanged()`: reagieren, wenn der Benutzer `imgparms.stretch` ändert

Wird zentral aufgerufen, sobald sich dieses Element ändert; die Standardimplementierung streckt `_image` bereits neu und ruft kostenlos `refreshPreview()` auf. `Stacker` überschreibt es stattdessen, weil es gar kein festes `_image` hält — es liest bei jeder Stretch-Änderung die eigene bereits gespeicherte Stack-FITS-Datei erneut von der Platte:

```cpp
// src/modules/stacker/stacker.cpp
void Stacker::onStretchModeChanged()
{
    // Re-reads the FITS already on disk from the last stack update -
    // no-op if nothing has been saved yet this session
    // (mStackDestinationPath doesn't exist on disk).
    if (!mStackDestinationPath.isEmpty() && QFileInfo::exists(mStackDestinationPath))
    {
        onStackSaved(mStackDestinationPath);
    }
}
```

## `atomicSaveJpeg()`: warum jedes Schreiben der Vorschau darüber läuft

Ein einfaches `QImage::save()` kann einen Leser (nginx, der `/ostmedia/` per `sendfile()` ausliefert) mitten im Schreiben auf eine halb geschriebene Datei blicken lassen. `atomicSaveJpeg()` schreibt zunächst in eine temporäre Datei und benennt sie dann an ihren Platz um — ein Umbenennen ist atomar, sodass ein gleichzeitiger Leser immer entweder die vorherige vollständige Datei oder die neue sieht, nie eine unvollständige. Als `static` auf `Basemodule` deklariert, identisch verwendet von jedem Modul mit Live-Vorschau (`Navigator`, `Allsky`, `Guider`, `Inspector`, `Dofassistant`...):

```cpp
// src/modules/allsky/allsky.cpp, two different previews of the same module
atomicSaveJpeg(imageStacked, getWebroot() + "/" + getModuleName() + "/" + mFolder + "/stacked.jpeg");
atomicSaveJpeg(mKeog,        getWebroot() + "/" + getModuleName() + "/" + mFolder + "/keogram.jpeg");
```

Früher war es eine byteidentische Kopie derselben statischen Funktion, dupliziert in der eigenen `.cpp`-Datei jedes Moduls — nach `Basemodule` verschoben, genau damit ein Fix an der Schreiben-dann-Umbenennen-Logik selbst nur noch einmal passieren muss.
