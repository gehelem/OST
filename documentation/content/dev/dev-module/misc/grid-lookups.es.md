---
title: Búsquedas en grilla basadas en clave
weight: 40
description: "findGridRow y las sobrecargas keyCol/keyValue de getGridString/getGridFloat/getGridInt"
---

[Grillas]({{% relref "../basics/grids.es.md" %}}) muestra cómo leer una celda de grilla por índice de fila: `getString(prop, elt, line)` y compañía. Ese índice tiene que venir de alguna parte — normalmente un bucle, o `mCurrentLine` seguido por lo que esté ejecutando esa fila en ese momento. A veces ninguno de los dos aplica: la fila que se quiere está identificada por el *valor* de una de sus propias columnas, no por su posición.

## `findGridRow()`: convertir un valor de clave en un índice de fila

`Sequencer` mantiene una grilla `focusprofiles` que asocia una posición de filtro al perfil de foco que hay que solicitar para ella. Dado el índice de filtro actual, necesita la fila correspondiente — no la n-ésima:

```cpp
// src/modules/sequencer/sequencer.cpp, findGridRow() comment
int findGridRow(const QString &propName, const QString &keyCol, const QString &keyValue);
```

Lee la columna clave mediante el getter que coincide con su tipo de elemento *realmente* declarado (`int`/`float`/`string`), no a ciegas como string — el comentario sobre su propia implementación explica por qué importa:

```cpp
// libs/basemodule.cpp
int Basemodule::findGridRow(const QString &propName, const QString &keyCol, const QString &keyValue)
{
    // Read the key column through the getter matching its real declared
    // type, not blindly as a string: getString(prop, elt, line) hard
    // static_cast<ValueString*>'s the grid cell, undefined behavior for
    // any other type (found while making sequencer's "filter" an int key
    // column, issue #240 - this generic helper is shared by every module,
    // so any future int/float-keyed grid would have hit the same crash).
    ...
}
```

Ese issue es precisamente la razón por la que una búsqueda tipada por clave pertenece al propio `Basemodule`, en lugar de reimplementarse en cada módulo: una versión naíf de "recorrer y comparar como string" está a un solo grid con clave entera de caer en comportamiento indefinido.

## Las sobrecargas `keyCol`/`keyValue`: saltarse el índice del todo

Encontrar la fila suele ser solo un medio para leer una celda de ella — `getGridString()`/`getGridFloat()`/`getGridInt()` tienen cada una una segunda sobrecarga que hace ambos pasos a la vez:

```cpp
QString getGridString(const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
double  getGridFloat (const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
long    getGridInt   (const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
```

```cpp
// src/modules/sequencer/sequencer.cpp, SMFocusing()
QString focusProfile = getGridString("focusprofiles", "profile", "filter", QString::number(mCurrentFilterIndex));
```

Una sola llamada: "en `focusprofiles`, la columna `profile` de la fila que tenga `filter` igual al índice actual" — sin `findGridRow()` intermedio, sin variable de índice que mantener.

Las sobrecargas simples, basadas en índice, siguen siendo la herramienta correcta una vez que ya se tiene una fila en mano — por ejemplo un bucle de ejecución que ya sigue `mCurrentLine`:

```cpp
// src/modules/sequencer/sequencer.cpp, bumpLiveSequenceCounter()
int count = getGridInt("livesequence", column, mCurrentLine) + 1;
```

{{% notice style="info" title="getGridSize(), y el ángulo mGlobalDatastore" %}}
`getGridSize(propName)` (el número de filas — el propio límite de bucle de `findGridRow()`) completa el conjunto. Todas estas están declaradas públicas en `Basemodule`, específicamente para que también se puedan usar como `mGlobalDatastore->getGridString(...)` y leer una grilla perteneciente a **otra** instancia de módulo, no solo la propia — el comentario de documentación junto a ellas lo dice explícitamente. Ningún módulo del core ejercita hoy esa forma entre módulos; todo uso real de arriba lee una propiedad perteneciente al propio módulo que llama.
{{% /notice %}}
