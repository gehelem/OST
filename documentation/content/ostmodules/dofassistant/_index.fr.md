---
title: Dof Assistant
weight: 45
description: Génère et exécute des bibliothèques de trames de calibration dark/offset et flat
---

## Rôle

Le module Dof Assistant construit et exécute des séquences de trames de calibration pour une caméra : bibliothèques dark/offset (bias) sur une grille de températures et de réglages d'exposition/gain/offset, et bibliothèques de flats avec une boucle automatique de calibration d'exposition visant une bande d'ADU moyen donnée. Il remplace l'ancien module « darkassist », désormais supprimé.

## Appareils requis

| Appareil | Rôle |
|---|---|
| Caméra | Capture chaque trame de calibration |
| Roue à filtres | Sélectionne le filtre pour chaque ligne de la séquence de flats |

## Bibliothèque dark/offset

Les grilles **Temperatures**, **Exposures**, **Gains** et **Offsets** contiennent chacune une liste de valeurs candidates. **Create**/**Append** (dans **Generate**) construisent la grille **Sequence** comme le produit cartésien complet de ces quatre listes, chaque ligne étant étiquetée avec le **Frame type** choisi et le **Count** de prises par ligne - le moyen le plus rapide de couvrir toute une bibliothèque dark/offset sur plusieurs températures et combinaisons gain/offset en une seule exécution. **Clear sequence** la vide.

**Start sequence** exécute chaque ligne de **Sequence** dans l'ordre, en alimentant **Live sequence** avec le statut et la progression des prises de chaque ligne ; **Abort sequence** l'arrête.

## Bibliothèque de flats

**Flat parameters** contient les réglages partagés par toute l'exécution de flats : température, gain, offset, nombre de prises et une exposition de départ. **Filters** liste les emplacements propres à la roue à filtres sous forme d'interrupteurs on/off - ceux qui sont activés reçoivent un flat. **Start flats** construit, à partir de ces réglages, une ligne **Live sequence** (flats) par filtre sélectionné et les exécute à tour de rôle : pour chaque ligne, la boucle de calibration prend une prise de test à l'exposition courante, mesure son ADU moyen et ajuste l'exposition pour converger vers la bande cible définie dans **Flat calibration** (**Target ADU low/high**, en pourcentage de l'ADU max pour le **Bit depth** configuré), en abandonnant après **Max calibration shots** et en utilisant la dernière exposition essayée si la bande n'est jamais atteinte. **Enable camera cooling** demande la température cible de la ligne et l'attend avant de déclencher, aussi bien pour les séquences dark/offset que flat. **Abort flats** arrête l'exécution ; **Live sequence** indique l'exposition sur laquelle la boucle a convergé et le dernier ADU moyen mesuré pour chaque ligne.

## Progression

Le groupe **Progress** suit l'exécution dans son ensemble (**queue**) et la ligne courante (**line**) pendant que l'une ou l'autre séquence est en cours.
