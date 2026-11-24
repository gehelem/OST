---
title: Servir una imagen de previsualización en vivo
weight: 110
description: "_image, currentImage(), loadImageFromBlob/loadImageFromFits, onStretchModeChanged/refreshPreview, y atomicSaveJpeg"
---

Todo módulo imager ([Capturar una imagen]({{% relref "../indi-modules/capture.es.md" %}})) termina volviendo a derivar la misma pequeña cadena: llega una trama, se carga en un buffer de trabajo, y se escribe un JPEG de previsualización para que el frontend lo muestre. `IndiModule` provee las piezas; esta página trata de usarlas de forma segura.

## `_image`: la única trama residente del módulo — nunca la leas directamente

`_image` es un `QSharedPointer<fileio>`, reasignado cada vez que se carga un BLOB o archivo FITS nuevo. La trampa: llega un BLOB (y `_image` se reasigna) en el propio hilo de cliente INDI del módulo, completamente independiente de lo que el análisis de una trama anterior todavía esté haciendo en otro hilo. `Inspector` se topó con esto en vivo, dos veces, en dos funciones distintas:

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

La regla que esto da: **nunca leer `_image` desde código que sobreviva a una sola llamada síncrona** — cualquier cosa que se reanude más tarde en un callback (una señal de finalización de StellarSolver, un guardado asíncrono). Llamar a `currentImage()` una vez, conservar su propia instantánea *devuelta* durante todo el tiempo que se necesite la trama, y leer esa en el resto de la función.

## `loadImageFromBlob()`/`loadImageFromFits()`: la única forma sancionada de asignar `_image`

Ambas aplican `imgparms.stretch` automáticamente y aceptan un callback `afterLoad`, ejecutado antes de liberar el lock interno — el lugar natural para llamar a `refreshPreview()` o calcular estadísticas:

```cpp
// src/modules/dofassistant/dofassistant.cpp, newBLOB()
loadImageFromBlob(b, 64, [this]()
{
    getProperty("image")->setState(OST::Ok, true);
    refreshPreview();
});
```

`loadImageFromFits()` es la misma idea a partir de un archivo ya en disco — `Inspector` lo usa para dejar que el usuario vuelva a abrir una trama guardada previamente:

```cpp
// src/modules/inspector/inspector.cpp
bool ok = withinWebroot && loadImageFromFits(canonicalRequested, [this]()
{
    ...
});
```

## `refreshPreview()`: sobrecargar para redibujar tu propia previsualización

No hace nada por defecto — sobrecargarla para redibujar y republicar la previsualización (plana, o con una superposición) a partir de lo que devuelva `currentImage()` en ese momento. La versión de `Navigator` está cerca de la forma mínima que repite todo imager:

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

La propia versión de `Inspector` dibuja una superposición de ROI encima del mismo patrón base antes de guardar — la superposición es puramente cosmética, dibujada sobre una copia, nunca sobre el buffer que realmente lee cualquier análisis.

## `onStretchModeChanged()`: reaccionar a que el usuario cambie `imgparms.stretch`

Llamada centralmente cada vez que ese elemento cambia; la implementación por defecto ya vuelve a aplicar el stretch a `_image` y llama a `refreshPreview()` gratis. `Stacker` la sobrecarga en su lugar, porque no mantiene ninguna `_image` residente en absoluto — vuelve a leer su propio FITS de stack ya guardado desde disco en cada cambio de stretch:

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

## `atomicSaveJpeg()`: por qué toda escritura de previsualización pasa por ella

Un `QImage::save()` normal puede dejar a un lector (nginx sirviendo `/ostmedia/`, vía `sendfile()`) viendo un archivo a medio escribir. `atomicSaveJpeg()` escribe primero a un archivo temporal, y luego lo renombra para colocarlo en su sitio — un renombrado es atómico, así que un lector concurrente siempre ve o bien el archivo completo anterior o bien el nuevo, nunca uno parcial. Declarada `static` en `Basemodule`, usada de forma idéntica por todo módulo con previsualización en vivo (`Navigator`, `Allsky`, `Guider`, `Inspector`, `Dofassistant`...):

```cpp
// src/modules/allsky/allsky.cpp, two different previews of the same module
atomicSaveJpeg(imageStacked, getWebroot() + "/" + getModuleName() + "/" + mFolder + "/stacked.jpeg");
atomicSaveJpeg(mKeog,        getWebroot() + "/" + getModuleName() + "/" + mFolder + "/keogram.jpeg");
```

Antes era una copia byte a byte de la misma función estática duplicada en el propio `.cpp` de cada módulo — movida a `Basemodule` precisamente para que una corrección a la propia lógica de escribir-y-renombrar solo tenga que hacerse una vez.
