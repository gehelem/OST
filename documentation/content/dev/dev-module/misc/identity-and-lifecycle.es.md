---
title: Identidad, arranque y espacio en disco
weight: 10
description: "getWebroot, getMinFreePercent, getClassName, y el hook de arranque onAfterInit"
---

Este capítulo no tiene un único módulo de ejemplo que recorrer, a diferencia de los dos anteriores: cada tema de abajo es un helper autónomo de `Basemodule`/`IndiModule`, mostrado a través de cómo lo usa hoy un módulo real del core (`src/modules/...`) — no la serie pedagógica `hello*`.

## `getWebroot()`: dónde escribe un módulo sus propios archivos

Todo archivo que un módulo expone al frontend (un JPEG de previsualización, un FITS guardado, una carpeta de archivo) va bajo el mismo webroot, una subcarpeta por módulo:

```cpp
// src/modules/allsky/allsky.cpp
QDir dir;
dir.mkdir(getWebroot() + "/" + getModuleName());
dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder);
dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder + "/images");
```

`getModuleName()` (el nombre de esta instancia, no su clase — ver [Tipo, template y familia]({{% relref "../basics/types.es.md" %}})) evita que dos instancias de la misma clase de módulo choquen en disco. `Navigator` sigue el mismo patrón para su propia previsualización en vivo:

```cpp
// src/modules/navigator/navigator.cpp
atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);
```

(`atomicSaveJpeg()` en sí se trata en [Servir una imagen de previsualización en vivo]({{% relref "live-preview-frame.es.md" %}}).)

## `getMinFreePercent()`: la guardia de disco lleno que todo módulo de captura repite

Guardar una trama en un disco casi lleno es un modo de fallo real, no hipotético — varios módulos del core se protegen con exactamente la misma forma de comprobación justo antes de escribir:

```cpp
// src/modules/sequencer/sequencer.cpp, newBLOB()
QStorageInfo storage(mCurrentFolder);
qint64 freeBytes  = storage.bytesFree();
qint64 totalBytes = storage.bytesTotal();
if (totalBytes > 0 && freeBytes * 100 / totalBytes < getMinFreePercent())
{
    logWarning("Sequencer: disk too full (%1 MB free, threshold %2%) — FITS not saved: %3",
    {freeBytes / (1024 * 1024), getMinFreePercent(), mCurrentFolder});
}
```

`Allsky` y `Dofassistant` repiten el mismo par `QStorageInfo`/`getMinFreePercent()` antes de sus propios guardados. El umbral en sí (un porcentaje, no un tamaño absoluto) lo fija el controlador a nivel de servidor — un módulo nunca llama al `setMinFreePercent()` correspondiente, solo lo lee.

## `getClassName()`: almacenamiento por tipo, independiente del nombre de la instancia

`getClassName()` devuelve el tipo real C++/biblioteca del módulo (`"Sequencer"`, `"Focus"`...), la identidad sobre la que se indexan los perfiles y los datos almacenados por tipo — nunca el nombre de la instancia (`getModuleName()`) ni el template de visualización (ver [Tipo, template y familia]({{% relref "../basics/types.es.md" %}})). `Sequencer` lo usa para consultar el perfil *almacenado* de otra instancia sin cargarlo, de modo que un planificador pueda preguntar por la duración de una secuencia sin importar qué perfil esté activo en ese momento:

```cpp
// src/modules/sequencer/sequencer.cpp, onModuleQuery()
QJsonObject obj;
if (getDbProfile(getClassName(), params["profile"].toString(), obj))
{
    // obj is this profile's own stored JSON, as last saved — not the
    // live datastore, and not necessarily the profile currently loaded.
    ...
}
```

## `onAfterInit()`: se ejecuta una sola vez, justo tras la construcción — y debe encadenar hacia arriba

`IndiModule::onAfterInit()` es lo que realmente implementa `indiatstart`/`devatstart`/`confsatstart` ([Conectarse a un device]({{% relref "../indi-modules/connecting.es.md" %}})) — conectarse al servidor INDI y/o a sus devices una sola vez, justo tras instanciarse el módulo (`Controller::loadModule()`), sin volver a considerarlo nunca en una reconexión manual posterior. Un módulo que necesita su propio paso de arranque, único, también lo sobrecarga, pero **debe** llamar primero a la implementación del padre, o la conexión de arranque deja de ocurrir para él, en silencio:

```cpp
// src/modules/allsky/allsky.cpp
void Allsky::onAfterInit(void)
{
    IndiModule::onAfterInit();
    checkArchives();
};
```

```cpp
// src/modules/parkmanager/parkmanager.cpp
void Parkmanager::onAfterInit(void)
{
    IndiModule::onAfterInit();
}
```

La sobrecarga de `Parkmanager` no hace nada más allá del propio encadenamiento — existe solo para que quien busque "qué pasa en el arranque" encuentre una sobrecarga explícita y localizable, en lugar de preguntarse si el comportamiento se olvidó.

{{% notice style="info" title="No cubierto aquí: killMe, sendDump, getModuleInfo, getAvailableModuleLibs, getHelpContent, setMinFreePercent" %}}
Estos también viven en `Basemodule`, pero son la propia API del **controlador** para gestionar una instancia de módulo desde fuera (listarla, consultar sus metadatos, descargarla, fijar el umbral de disco de arriba) — ningún módulo del core los llama nunca sobre sí mismo. Pertenecen al lado controlador/arquitectura de la documentación, no a "lo que puede hacer un módulo", que es el alcance de este capítulo.
{{% /notice %}}
