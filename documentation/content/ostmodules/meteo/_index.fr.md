---
title: Meteo
weight: 65
description: Surveille et trace dans le temps n'importe quelle propriété d'appareil INDI
---

## Rôle

Le module Meteo surveille un ensemble choisi de valeurs appareil/propriété/élément INDI - typiquement les mesures de température, d'humidité, de couverture nuageuse ou de vent d'une station météo, mais tout widget numérique présent sur le bus fonctionne - et les enregistre dans le temps sous forme d'un historique graphique partagé. Il n'a pas d'appareil propre : les propriétés de n'importe quel appareil déjà connecté peuvent être utilisées.

## Appareils requis

Aucun directement - Meteo lit les valeurs des appareils déjà connectés via d'autres modules (le plus souvent une station météo).

## Paramètres

| Paramètre | Description |
|---|---|
| **Refresh interval (s)** | Fréquence d'échantillonnage des valeurs surveillées et d'ajout à l'historique |
| **Keep x values** | Nombre de points d'historique conservés par valeur surveillée |

## Surveillance d'une valeur

**Indi widgets to search** permet de rechercher un appareil/propriété/élément en tapant une partie de son id ou de son libellé ; sélectionner un résultat l'ajoute à **Indi widgets to watch**. Chaque entrée surveillée peut optionnellement être tracée sur le **Common graph** (un graphique partagé superposant toutes les entrées qui le demandent) avec sa propre couleur RGB. **Reset** (dans **Actions**) efface l'historique enregistré.
