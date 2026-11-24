---
title: Schlüsselbasierte Grid-Lookups
weight: 40
description: "findGridRow und die keyCol/keyValue-Überladungen von getGridString/getGridFloat/getGridInt"
---

[Grids]({{% relref "../basics/grids.de.md" %}}) zeigt das Lesen einer Grid-Zelle über den Zeilenindex: `getString(prop, elt, line)` und Verwandte. Dieser Index muss irgendwoher kommen — meist aus einer Schleife, oder aus `mCurrentLine`, das von dem mitgeführt wird, was die Zeile gerade ausführt. Manchmal passt keines von beiden: Die gewünschte Zeile wird durch den *Wert* einer ihrer eigenen Spalten identifiziert, nicht durch ihre Position.

## `findGridRow()`: einen Schlüsselwert in einen Zeilenindex umwandeln

`Sequencer` führt ein Grid `focusprofiles`, das einen Filterplatz auf das dafür anzufragende Fokusprofil abbildet. Beim aktuellen Filterindex braucht es die passende Zeile — nicht die n-te:

```cpp
// src/modules/sequencer/sequencer.cpp, findGridRow() comment
int findGridRow(const QString &propName, const QString &keyCol, const QString &keyValue);
```

Es liest die Schlüsselspalte über den Getter, der zum *tatsächlichen* deklarierten Elementtyp passt (`int`/`float`/`string`), nicht blind als String — der Kommentar in der eigenen Implementierung erklärt, warum das wichtig ist:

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

Genau dieses Issue ist der Grund, warum ein typisierter Lookup in `Basemodule` selbst gehört, statt pro Modul neu implementiert zu werden: Eine naive "Schleife und Vergleich als String"-Version ist nur ein int-geschlüsseltes Grid von undefiniertem Verhalten entfernt.

## Die `keyCol`/`keyValue`-Überladungen: den Index ganz überspringen

Die Zeile zu finden ist meist nur Mittel zum Zweck, um eine Zelle daraus zu lesen — `getGridString()`/`getGridFloat()`/`getGridInt()` haben jeweils eine zweite Überladung, die beide Schritte auf einmal erledigt:

```cpp
QString getGridString(const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
double  getGridFloat (const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
long    getGridInt   (const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
```

```cpp
// src/modules/sequencer/sequencer.cpp, SMFocusing()
QString focusProfile = getGridString("focusprofiles", "profile", "filter", QString::number(mCurrentFilterIndex));
```

Ein Aufruf: "in `focusprofiles`, die `profile`-Spalte der Zeile, deren `filter` dem aktuellen Index entspricht" — kein zwischengeschaltetes `findGridRow()`, keine Indexvariable, die man mitführen muss.

Die einfachen, indexbasierten Überladungen sind weiterhin das richtige Werkzeug, wenn man bereits eine Zeile in der Hand hat — z. B. eine Ausführungsschleife, die ohnehin `mCurrentLine` mitführt:

```cpp
// src/modules/sequencer/sequencer.cpp, bumpLiveSequenceCounter()
int count = getGridInt("livesequence", column, mCurrentLine) + 1;
```

{{% notice style="info" title="getGridSize() und der mGlobalDatastore-Aspekt" %}}
`getGridSize(propName)` (die Zeilenanzahl — die Schleifengrenze von `findGridRow()` selbst) rundet die Sammlung ab. Alle diese Methoden sind auf `Basemodule` öffentlich deklariert, gerade damit sie auch als `mGlobalDatastore->getGridString(...)` verwendbar sind, um ein Grid zu lesen, das **einem anderen** Modul gehört, nicht nur dem eigenen — der Doc-Kommentar daneben sagt das ausdrücklich. Kein Core-Modul nutzt diese modulübergreifende Form heute; jede tatsächliche Verwendung oben liest eine Property, die dem aufrufenden Modul selbst gehört.
{{% /notice %}}
