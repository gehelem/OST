---
title: Recherches dans une grille par clé
weight: 40
description: "findGridRow et les surcharges keyCol/keyValue de getGridString/getGridFloat/getGridInt"
---

[Les grilles]({{% relref "../basics/grids.fr.md" %}}) montre la lecture d'une cellule de grille par index de ligne : `getString(prop, elt, line)` et ses semblables. Cet index doit venir de quelque part — généralement une boucle, ou `mCurrentLine` suivi par ce qui est en train d'exécuter cette ligne. Parfois, ni l'un ni l'autre ne s'applique : la ligne voulue est identifiée par la *valeur* d'une de ses propres colonnes, pas par sa position.

## `findGridRow()` : transformer une valeur de clé en index de ligne

`Sequencer` maintient une grille `focusprofiles` associant un emplacement de filtre au profil de focus à demander pour celui-ci. Étant donné l'index de filtre courant, il lui faut la ligne correspondante — pas la n-ième :

```cpp
// src/modules/sequencer/sequencer.cpp, findGridRow() comment
int findGridRow(const QString &propName, const QString &keyCol, const QString &keyValue);
```

Elle lit la colonne clé via le getter correspondant à son *vrai* type d'élément déclaré (`int`/`float`/`string`), pas naïvement comme une chaîne — le commentaire de sa propre implémentation explique pourquoi c'est important :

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

Ce ticket est exactement la raison pour laquelle une recherche typée par clé a sa place dans `Basemodule` lui-même plutôt que d'être réimplémentée module par module : une version naïve « boucler et comparer comme une chaîne » n'est qu'à une grille à clé int ou float du comportement indéfini.

## Les surcharges `keyCol`/`keyValue` : sauter complètement l'index

Trouver la ligne n'est généralement qu'un moyen de lire une cellule de celle-ci — `getGridString()`/`getGridFloat()`/`getGridInt()` ont chacune une seconde surcharge qui fait les deux étapes en une fois :

```cpp
QString getGridString(const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
double  getGridFloat (const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
long    getGridInt   (const QString &propName, const QString &colName, const QString &keyCol, const QString &keyValue);
```

```cpp
// src/modules/sequencer/sequencer.cpp, SMFocusing()
QString focusProfile = getGridString("focusprofiles", "profile", "filter", QString::number(mCurrentFilterIndex));
```

Un seul appel : « dans `focusprofiles`, la colonne `profile` de la ligne dont `filter` vaut l'index courant » — pas de `findGridRow()` intermédiaire, pas de variable d'index à conserver.

Les surcharges simples, basées sur l'index, restent le bon outil une fois qu'on a déjà une ligne en main — par exemple une boucle d'exécution qui suit déjà `mCurrentLine` :

```cpp
// src/modules/sequencer/sequencer.cpp, bumpLiveSequenceCounter()
int count = getGridInt("livesequence", column, mCurrentLine) + 1;
```

{{% notice style="info" title="getGridSize(), et l'angle mGlobalDatastore" %}}
`getGridSize(propName)` (le nombre de lignes — la borne de boucle de `findGridRow()` lui-même) complète l'ensemble. Tous sont déclarés publics sur `Basemodule`, spécifiquement pour être aussi utilisables sous la forme `mGlobalDatastore->getGridString(...)` afin de lire une grille appartenant à **un autre** module, pas seulement au sien propre — le commentaire de doc à côté d'eux le dit explicitement. Aucun module du cœur n'exerce cette forme inter-modules aujourd'hui ; chaque usage réel ci-dessus lit une propriété appartenant au module appelant lui-même.
{{% /notice %}}
