---
title: Développement de modules
weight: 20
description: "Comment écrire un module OST : des bases du framework jusqu'aux modules pilotant du matériel INDI"
---

Cette section documente comment écrire un module OST — la brique qui expose une fonctionnalité (pilotage de matériel, traitement, logique métier) au reste du serveur et aux clients connectés.

Le contenu est organisé en trois chapitres, à suivre dans l'ordre pour qui découvre le sujet :

1. **[Les bases]({{% relref "basics/_index.fr.md" %}})** — tout ce qui ne demande aucun matériel : le squelette d'un module, le modèle de données (propriétés/éléments), les mécanismes du framework (mise à jour automatique, grilles, graphes, listes de valeurs, profils) et la relation maître/esclave entre modules.
2. **[Modules INDI]({{% relref "indi-modules/_index.fr.md" %}})** — ce qui s'ajoute quand un module pilote réellement un device INDI (caméra, monture, filtre...).
3. **[Divers]({{% relref "misc/_index.fr.md" %}})** — ce qui ne rentre dans aucune des deux catégories précédentes.

Chaque notion est illustrée par un module d'exemple réel et minimal, du dépôt [`ost/ostmodules`](https://gitlab.ostserver.fr/ost/ostmodules), construit pour cette documentation et pensé pour être lu, copié et modifié.

{{% children description="true" %}}
