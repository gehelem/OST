---
title: Ricerche nelle griglie basate su chiave
weight: 40
description: "findGridRow e gli overload keyCol/keyValue di getGridString/getGridFloat/getGridInt"
---

[Griglie]({{% relref "../basics/grids.it.md" %}}) mostra come leggere una cella di una griglia tramite l'indice di riga: `getString(prop, elt, line)` e simili. Quell'indice deve venire da qualche parte — di solito un ciclo, o `mCurrentLine` tenuto da ciò che sta attualmente eseguendo quella riga. A volte nessuno dei due si applica: la riga che si vuole è identificata dal *valore* di una delle sue colonne, non dalla sua posizione.

## `findGridRow()`: trasformare un valore chiave in un indice di riga

`Sequencer` mantiene una griglia `focusprofiles` che mappa uno slot di filtro al profilo di focus da richiedere per esso. Dato l'indice del filtro corrente, serve la riga corrispondente — non la n-esima:

```cpp
// src/modules/sequencer/sequencer.cpp, findGridRow() comment
int findGridRow(const QString &propName, const QString &keyCol, const QString &keyValue);
```

Legge la colonna chiave tramite il getter che corrisponde al suo tipo di elemento *effettivamente* dichiarato (`int`/`float`/`string`), non ciecamente come stringa — il commento sulla sua stessa implementazione spiega perché questo conta:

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

Quel problema è esattamente il motivo per cui una ricerca tipizzata sulla chiave appartiene a `Basemodule` stesso piuttosto che essere reimplementata per ogni modulo: una versione naïf "ciclo e confronto come stringa" è a una sola griglia con chiave int di distanza da un comportamento indefinito.

## Gli overload `keyCol`/`keyValue`: saltare del tutto l'indice

Trovare la riga di solito è solo un mezzo per leggere una cella da essa — `getGridString()`/`getGridFloat()`/`getGridInt()` hanno ciascuna un secondo overload che fa entrambi i passi in una volta:

```cpp
QString getGridString(const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
double  getGridFloat (const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
long    getGridInt   (const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
```

```cpp
// src/modules/sequencer/sequencer.cpp, SMFocusing()
QString focusProfile = getGridString("focusprofiles", "profile", "filter", QString::number(mCurrentFilterIndex));
```

Una sola chiamata: "in `focusprofiles`, la colonna `profile` di qualunque riga abbia `filter` uguale all'indice corrente" — nessun `findGridRow()` intermedio, nessuna variabile di indice da conservare.

Gli overload semplici, basati su indice, restano lo strumento giusto quando si ha già una riga in mano — per esempio un ciclo di esecuzione che tiene già traccia di `mCurrentLine`:

```cpp
// src/modules/sequencer/sequencer.cpp, bumpLiveSequenceCounter()
int count = getGridInt("livesequence", column, mCurrentLine) + 1;
```

{{% notice style="info" title="getGridSize(), e l'aspetto mGlobalDatastore" %}}
`getGridSize(propName)` (il numero di righe — il limite del ciclo di `findGridRow()` stesso) completa l'insieme. Tutte queste funzioni sono dichiarate pubbliche su `Basemodule`, specificamente perché siano utilizzabili anche come `mGlobalDatastore->getGridString(...)` per leggere una griglia appartenente a **un'altra** istanza di modulo, non solo alla propria — il commento di documentazione accanto a esse lo dice esplicitamente. Nessun modulo del core esercita oggi questa forma cross-modulo; ogni utilizzo reale sopra legge una proprietà appartenente al modulo chiamante stesso.
{{% /notice %}}
