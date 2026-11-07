---
title: Les bases
weight: 10
description: "Le framework de module OST sans aucun matériel : squelette, propriétés, mise à jour, grilles, graphes, listes de valeurs, profils, relation maître/esclave"
---

Ce chapitre couvre tout ce qu'un module OST peut faire **sans piloter aucun device INDI** — ce qui constitue déjà l'essentiel du framework : le modèle de données (propriétés et éléments), comment réagir à une écriture, comment construire ou modifier ce modèle dynamiquement, les types d'éléments disponibles, les grilles et les graphes, les listes de valeurs, la persistance en profils, et la façon dont deux modules collaborent (maître/esclave).

Chaque page s'appuie sur un module d'exemple réel, minimal, du dépôt [`ost/ostmodules`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples) — à lire, charger et modifier librement.

{{% children description="true" %}}
