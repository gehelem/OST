---
title: Servire un'immagine di anteprima live
weight: 110
description: "_image, currentImage(), loadImageFromBlob/loadImageFromFits, onStretchModeChanged/refreshPreview, e atomicSaveJpeg"
---

Ogni modulo imager ([Acquisire un'immagine]({{% relref "../indi-modules/capture.it.md" %}})) finisce per ricostruire la stessa piccola catena: arriva un frame, viene caricato in un buffer di lavoro, e viene scritto un JPEG di anteprima perché il frontend lo mostri. `IndiModule` fornisce i pezzi; questa pagina riguarda l'uso sicuro di essi.

## `_image`: l'unico frame residente del modulo — non leggerlo mai direttamente

`_image` è uno `QSharedPointer<fileio>`, riassegnato ogni volta che viene caricato un nuovo BLOB o file FITS. La trappola: un BLOB arriva (e `_image` viene riassegnato) sul thread client INDI proprio del modulo, in modo del tutto indipendente da qualsiasi analisi di un frame precedente ancora in corso su un altro thread. `Inspector` l'ha colpita dal vivo, due volte, in due funzioni diverse:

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

La regola che ne deriva: **non leggere mai `_image` da codice che sopravvive a una singola chiamata sincrona** — qualsiasi cosa che riprende più tardi in un callback (un segnale di completamento di StellarSolver, un salvataggio asincrono). Chiamare `currentImage()` una volta, conservare lo snapshot *restituito* per tutto il tempo in cui il frame è necessario, e leggere quello per il resto della funzione.

## `loadImageFromBlob()`/`loadImageFromFits()`: l'unico modo autorizzato di assegnare `_image`

Entrambi applicano automaticamente `imgparms.stretch` e accettano un callback `afterLoad`, eseguito prima che il lock interno venga rilasciato — il posto naturale per chiamare `refreshPreview()` o calcolare statistiche:

```cpp
// src/modules/dofassistant/dofassistant.cpp, newBLOB()
loadImageFromBlob(b, 64, [this]()
{
    getProperty("image")->setState(OST::Ok, true);
    refreshPreview();
});
```

`loadImageFromFits()` è la stessa idea partendo da un file già su disco — `Inspector` la usa per permettere all'utente di riaprire un frame salvato precedentemente:

```cpp
// src/modules/inspector/inspector.cpp
bool ok = withinWebroot && loadImageFromFits(canonicalRequested, [this]()
{
    ...
});
```

## `refreshPreview()`: sovrascrivere per ridisegnare la propria anteprima

No-op di default — sovrascriverla per ridisegnare e ripubblicare l'anteprima (semplice, o con una sovrapposizione) a partire da ciò che `currentImage()` restituisce in questo momento. La versione di `Navigator` è vicina alla forma minima che ogni imager ripete:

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

La versione di `Inspector` disegna una sovrapposizione ROI sopra lo stesso schema di base prima di salvare — la sovrapposizione è puramente cosmetica, disegnata su una copia, mai sul buffer che un'analisi legge realmente.

## `onStretchModeChanged()`: reagire al cambio di `imgparms.stretch` da parte dell'utente

Chiamata centralmente ogni volta che quell'elemento cambia; l'implementazione di default ristira già `_image` e chiama gratuitamente `refreshPreview()`. `Stacker` la sovrascrive invece, perché non mantiene affatto un `_image` residente — rilegge dal disco il proprio stack FITS già salvato a ogni cambio di stretch:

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

## `atomicSaveJpeg()`: perché ogni scrittura di anteprima passa da qui

Un semplice `QImage::save()` può lasciare un lettore (nginx che serve `/ostmedia/`, via `sendfile()`) a guardare un file scritto a metà durante la scrittura. `atomicSaveJpeg()` scrive prima in un file temporaneo, poi lo rinomina al suo posto — una rinomina è atomica, quindi un lettore concorrente vede sempre o il file completo precedente o quello nuovo, mai uno parziale. Dichiarata `static` su `Basemodule`, usata in modo identico da ogni modulo con un'anteprima live (`Navigator`, `Allsky`, `Guider`, `Inspector`, `Dofassistant`...):

```cpp
// src/modules/allsky/allsky.cpp, two different previews of the same module
atomicSaveJpeg(imageStacked, getWebroot() + "/" + getModuleName() + "/" + mFolder + "/stacked.jpeg");
atomicSaveJpeg(mKeog,        getWebroot() + "/" + getModuleName() + "/" + mFolder + "/keogram.jpeg");
```

Era una copia byte per byte della stessa funzione statica duplicata nel proprio file `.cpp` di ogni modulo — spostata in `Basemodule` proprio perché una correzione alla logica di scrittura-poi-rinomina stessa debba avvenire una sola volta.
