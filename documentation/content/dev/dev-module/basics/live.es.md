---
title: Actualizaciones del lado del servidor
weight: 60
description: "Hacer evolucionar un valor sin acción del usuario, organizar la visualización con level1/level2, aislar las propiedades de actualización frecuente"
---

Módulo de ejemplo: [`hellotypes`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellotypes), propiedad `live`.

Todas las páginas anteriores reaccionaban a una escritura **que viene del cliente**. Un módulo también puede hacer evolucionar sus propios valores por sí mismo, típicamente desde un `QTimer`:

```cpp
QTimer *timer = new QTimer(this);
connect(timer, &QTimer::timeout, this, [this]()
{
    mValue += 2.0;
    getEltPrg("live", "progress")->setPrgValue(mValue, true);
});
timer->start(500);
```

Aquí no se aplica ninguna regla de permiso/`directedit`: este camino nunca pasa por una escritura del cliente, el módulo modifica directamente su propio datastore.

## Organizar la visualización: level1 y level2

`level1` crea una pestaña en la interfaz; `level2`, una subpestaña dentro de un `level1`. Dos propiedades que comparten el mismo `level1` aparecen en la misma pestaña, una debajo de la otra.

{{% notice style="tip" title="Una pestaña por propiedad, para una lectura simple" %}}
Dar un `level1` distinto a cada propiedad evita apilar varios bloques poco legibles en una misma pestaña — especialmente útil en cuanto una página presenta varias familias de datos distintas (como este módulo).
{{% /notice %}}

## Aislar las propiedades de actualización frecuente

Una propiedad se vuelve a volcar **en bloque** al cliente en cuanto cambia uno solo de sus elementos. Mezclar, en una misma propiedad, elementos animados (cada 500ms, por ejemplo) con elementos modificados raramente — una imagen, un flujo de vídeo — hace que estos últimos se recarguen/salten en cada tick, sin motivo.

{{% notice style="warning" title="Buena práctica: separar lo frecuente de lo raro" %}}
Aislar los elementos de actualización frecuente en su propia propiedad, incluso dentro de una misma familia conceptual (aquí, "los tipos de visualización"). El módulo de ejemplo separa así `display` (estático: luz, imagen, vídeo) de `live` (animado: barra, spinner).
{{% /notice %}}
