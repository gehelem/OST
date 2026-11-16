---
title: Mises à jour côté serveur
weight: 60
description: "Faire évoluer une valeur sans action utilisateur, organiser l'affichage avec level1/level2, isoler les propriétés à mise à jour fréquente"
---

Module d'exemple : [`hellotypes`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellotypes), propriété `live`.

Toutes les pages précédentes réagissaient à une écriture **venant du client**. Un module peut aussi faire évoluer ses propres valeurs tout seul, typiquement depuis un `QTimer` :

```cpp
QTimer *timer = new QTimer(this);
connect(timer, &QTimer::timeout, this, [this]()
{
    mValue += 2.0;
    getEltPrg("live", "progress")->setPrgValue(mValue, true);
});
timer->start(500);
```

Aucune règle de permission/`directedit` ne s'applique ici : ce chemin ne passe jamais par une écriture client, le module modifie directement son propre datastore.

## Organiser l'affichage : level1 et level2

`level1` crée un onglet dans l'interface ; `level2`, un sous-onglet à l'intérieur d'un `level1`. Deux propriétés qui partagent le même `level1` apparaissent dans le même onglet, l'une sous l'autre.

{{% notice style="tip" title="Un onglet par propriété, pour une lecture simple" %}}
Donner un `level1` distinct à chaque propriété évite d'empiler plusieurs blocs peu lisibles dans un même onglet — surtout utile dès qu'une page présente plusieurs familles de données différentes (comme ce module).
{{% /notice %}}

## Isoler les propriétés à mise à jour fréquente

Une propriété est redumpée **en bloc** au client dès qu'un seul de ses éléments change. Mélanger, dans une même propriété, des éléments animés (toutes les 500ms, par exemple) avec des éléments rarement modifiés — une image, un flux vidéo — fait recharger/sauter ces derniers à chaque tick, sans raison.

{{% notice style="warning" title="Bonne pratique : séparer le fréquent du rare" %}}
Isoler les éléments à mise à jour fréquente dans leur propre propriété, même au sein d'une même famille conceptuelle (ici, "les types d'affichage"). Le module d'exemple sépare ainsi `display` (statique : lumière, image, vidéo) de `live` (animé : barre, spinner).
{{% /notice %}}
