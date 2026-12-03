---
title: Stacker
weight: 85
description: Empile en direct les trames entrantes dans une image accumulée en cours
---

## Rôle

Le module Stacker empile en direct un flux de trames - provenant de la sortie BLOB de la caméra ou d'un dossier surveillé - dans une unique image accumulée, mise à jour à chaque nouvelle trame. Il fonctionne comme un petit pipeline (pré-traitement → alignement+empilement → post-traitement → sauvegarde), chaque étage sur son propre thread, afin qu'une étape lente ne bloque jamais les trames déjà en attente derrière elle.

## Appareils requis

| Appareil | Rôle |
|---|---|
| Caméra | Source des trames entrantes, lorsque **Camera BLOB** est la source d'entrée |

## Source d'entrée

**Input source** est soit **Camera BLOB** (trames capturées directement par l'appareil caméra), soit **Watch folder** (tout fichier FITS déposé dans **Watched folder path** par un autre outil ou module). Les deux modes alimentent le même pipeline.

## Pré-traitement

Avant l'empilement, une trame peut optionnellement subir **Remove hot pixels** (remplace un pixel nettement plus lumineux que la moyenne de ses voisins par cette moyenne) et/ou **Subtract master dark** (soustrait une trame dark maître chargée depuis **Master dark path**, écrêtée à zéro plutôt que laissée devenir négative).

## Alignement

**Align frames before stacking** recale chaque trame par rapport à la première trame de la session avant de l'accumuler, en utilisant soit **Star detection (SEP)** soit **Feature matching (OpenCV)** comme **Alignment method**. Une trame qui échoue à s'aligner, ou dont la forme ne correspond pas à celle de la trame de référence de la session, est rejetée et écartée plutôt que de corrompre le stack.

## Exécution d'une session

**Play** démarre (ou reprend) l'empilement ; **Pause** arrête d'accepter de nouvelles trames sans réinitialiser l'accumulateur, afin qu'un **Play** ultérieur continue à ajouter au même stack ; **Stop** réinitialise l'accumulateur pour une nouvelle session au **Play** suivant ; **State** indique idle/running/paused/stopping (un Stop pendant l'empilement attend encore la fin d'une éventuelle sauvegarde en cours avant de passer réellement à idle). **Status** indique également, pour chaque étage du pipeline, sa propre profondeur de file et son état occupé/inactif, utile pour repérer où une étape lente s'accumule. **Stack** indique combien de trames ont été intégrées dans le résultat courant, et **Image** est le résultat empilé en direct lui-même.
