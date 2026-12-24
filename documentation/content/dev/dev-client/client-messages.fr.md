---
title: Messages Client → Serveur
weight: 50
description: "Tous les messages JSON que les clients peuvent envoyer au serveur OST"
---

## Format des messages

Chaque message est un objet JSON avec **une seule clé de premier niveau** identifiant la commande. La valeur est un objet dont la structure dépend de la commande.

Toutes les clés de commandes client sont en **MAJUSCULES** (ex. `DU`, `SV`, `SA`, `GC`).

---

## Index des commandes

| Clé | Description |
|---|---|
| [`DU`](#du) | Demander le dump complet |
| [`XX`](#xx) | Heartbeat / keepalive |
| [`LO`](#lo) | Connexion |
| [`IL`](#il) | Changer la langue |
| [`SV`](#sv) | Envoyer la valeur d'un seul élément |
| [`SA`](#sa) | Envoyer toutes les valeurs d'éléments |
| [`DP`](#dp) | Demander le dump d'une propriété |
| [`I1`](#i1) | Clic sur preicon1 de propriété |
| [`I2`](#i2) | Clic sur preicon2 de propriété |
| [`I3`](#i3) | Clic sur posticon1 de propriété |
| [`I4`](#i4) | Clic sur posticon2 de propriété |
| [`J1`](#j1) | Clic sur preicon d'élément |
| [`J2`](#j2) | Clic sur posticon d'élément |
| [`PL`](#pl) | Charger un profil |
| [`PS`](#ps) | Sauvegarder un profil |
| [`GC`](#gc) | Créer une ligne de grille |
| [`GU`](#gu) | Mettre à jour une ligne de grille |
| [`GD`](#gd) | Supprimer une ligne de grille |
| [`GF`](#gf) | Sélectionner une ligne de grille |
| [`GH`](#gh) | Monter une ligne de grille |
| [`GB`](#gb) | Descendre une ligne de grille |
| [`GR`](#gr) | Réinitialiser (vider) la grille |
| [`CL`](#cl) | Charger une configuration de modules |
| [`CS`](#cs) | Sauvegarder la configuration courante |
| [`CD`](#cd) | Supprimer une configuration sauvegardée |
| [`CE`](#ce) | Créer une configuration sauvegardée vide |
| [`CA`](#ca) | Ajouter/mettre à jour un module d'une configuration sauvegardée |
| [`CK`](#ck) | Retirer un module d'une configuration sauvegardée |
| [`CU`](#cu) | Mettre à jour le setup équipement/optiques d'une configuration sauvegardée |
| [`FS`](#fs) | Choisir le dossier de fichiers surveillé |
| [`FA`](#fa) | Ajouter/retirer un élément du webroot à la sélection d'export |
| [`FC`](#fc) | Vider la sélection d'export |
| [`FZ`](#fz) | Zipper la sélection d'export courante, comme nouveau job |
| [`ML`](#ml) | Charger un module |
| [`MK`](#mk) | Décharger un module |
| [`MR`](#mr) | Relire les bibliothèques de modules installées |
| [`LP`](#lp) | Purger les messages de log d'un ou plusieurs émetteurs |
| [`QY`](#qy) | Interroger un module (mécanisme inter-module, pas destiné au client) |
| [`YA`](#indi) | Démarrer le serveur INDI embarqué |
| [`YZ`](#indi) | Arrêter le serveur INDI embarqué |
| [`YL`](#indi) | Charger un driver INDI |
| [`YR`](#indi) | Recharger un driver INDI |
| [`YS`](#indi) | Arrêter un driver INDI |
| [`YC`](#indi) | Connecter le périphérique d'un driver INDI |
| [`YD`](#indi) | Déconnecter le périphérique d'un driver INDI |
| [`YT`](#indi) | Tuer un process INDI brut au niveau OS (diagnostic) |
| [`YX`](#indi) | Scanner le matériel USB connecté et démarrer les drivers correspondants |
| [`YQ`](#indi) | Lister les périphériques USB-série connectés pour appairage manuel |
| [`YW`](#indi) | Confirmer le driver d'un périphérique USB-série |
| [`YV`](#indi) | Supprimer l'appairage d'un périphérique USB-série |
| [`YE`](#indi) | Démarrer un équipement (drivers et périphériques) |
| [`YF`](#indi) | Arrêter un équipement |

---

Tous les messages ciblant un module ou une propriété utilisent l'enveloppe suivante :

```json
{
  "COMMANDE": {
    "m": {
      "NomDuModule": {
        "p": {
          "nomDeLaPropriété": { ... }
        }
      }
    }
  }
}
```

où `m` désigne *modules* et `p` désigne *properties*.

---

## Gestion de session

### `DU` — Demander le dump complet {#du}

Doit être envoyé immédiatement après la connexion. Le serveur répond avec un message `d` contenant tous les modules.

```json
{ "DU": { "language": "fr" } }
```

| Champ | Description |
|---|---|
| `language` | Langue préférée pour les libellés traduits (`"en"`, `"fr"`, etc.) |

---

### `XX` — Heartbeat {#xx}

À envoyer toutes les 30 secondes pour maintenir la connexion active. Le serveur répond avec `xx`.

```json
{ "XX": {} }
```

---

### `LO` — Connexion {#lo}

Requis lorsque le serveur a le contrôle d'accès activé (`grant-client` vaut `"-1"` dans la réponse dump).

```json
{
  "LO": {
    "user": "username",
    "pw": "password",
    "language": "fr"
  }
}
```

---

### `IL` — Changer la langue {#il}

Modifie la langue des libellés traduits sans se reconnecter.

```json
{ "IL": { "language": "fr" } }
```

---

## Mise à jour des valeurs de propriété

### `SV` — Envoyer la valeur d'un seul élément {#sv}

À utiliser lorsque `directedit` est `true` sur l'élément — envoie immédiatement la valeur d'un seul élément. Sur un élément à `directedit: false`, le backend le rejette (erreur dans le log du module, rien n'est appliqué) : utiliser `SA` à la place.

```json
{
  "SV": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {
            "e": {
              "iterations": 7
            }
          }
        }
      }
    }
  }
}
```

`e` contient une seule paire `nomÉlément: valeur`.

---

### `SA` — Envoyer toutes les valeurs d'éléments {#sa}

Utilisé pour soumettre tous les éléments éditables d'une propriété en une fois (ex. depuis un formulaire). Également utilisé lorsque `directedit` est `false`.

```json
{
  "SA": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {
            "e": {
              "iterations": 7,
              "exposure": 3.5,
              "active": true
            }
          }
        }
      }
    }
  }
}
```

{{% notice style="warning" title="Toujours envoyer tous les éléments" %}}
Un `SA` doit contenir tous les éléments éditables de la propriété. Si un seul manque, le backend n'applique rien du tout — pas même les éléments présents — et journalise un avertissement côté serveur (visible côté client via un message `l`). Ce n'est pas un cas à gérer avec une dégradation gracieuse : c'est le signe d'un bug dans le client, qui doit toujours envoyer l'ensemble complet des éléments.
{{% /notice %}}

---

### `DP` — Demander le dump d'une propriété {#dp}

Demande au serveur de renvoyer l'état complet d'une propriété, comme si elle venait d'être (re)chargée — utile pour forcer le rafraîchissement d'une propriété qu'un client soupçonne d'être désynchronisée, sans recharger tout le module. Le serveur répond par un message [`ap`]({{% relref "server-messages.fr.md" %}}#ap) pour cette seule propriété.

```json
{
  "DP": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {}
        }
      }
    }
  }
}
```

Pas de champ `e` : `DP` cible la propriété entière, pas un élément particulier.

---

## Actions sur les icônes {#icon-actions}

`preicon1`/`preicon2`/`posticon1`/`posticon2` (propriétés) et `preicon`/`posticon` (éléments, voir [Modèle de données]({{% relref "structure.fr.md" %}})) ne sont pas des décorations : chacune est une **action cliquable**. Une valeur non vide est le nom de l'icône Google Fonts (Material Icons) à afficher ; cliquer sur l'icône affichée envoie la commande correspondante ci-dessous **sans aucune valeur ni paramètre** — un payload vide qui cible simplement la propriété (ou l'élément). Ce que fait réellement l'action côté serveur (sauvegarder un profil, charger un profil, lancer un processus...) dépend entièrement du module ; le seul rôle du client est d'afficher l'icône et de transmettre le clic tel quel.

Une **chaîne vide signifie qu'il n'y a aucune icône dans cet emplacement** — rien à afficher, et donc rien à cliquer ni à envoyer. Ne pas afficher de substitut ni brancher de gestionnaire de clic pour un champ icône vide.

### `I1` — Clic sur preicon1 de propriété {#i1}

```json
{
  "I1": {
    "m": {
      "Focus": {
        "p": {
          "saveprofile": {}
        }
      }
    }
  }
}
```

### `I2` — Clic sur preicon2 de propriété {#i2}

```json
{
  "I2": {
    "m": {
      "Focus": {
        "p": {
          "loadprofile": {}
        }
      }
    }
  }
}
```

### `I3` — Clic sur posticon1 de propriété {#i3}

Même structure que `I1` / `I2`.

### `I4` — Clic sur posticon2 de propriété {#i4}

Même structure que `I1` / `I2`.

---

### `J1` — Clic sur preicon d'élément {#j1}

```json
{
  "J1": {
    "m": {
      "Focus": {
        "p": {
          "devices": {
            "e": {
              "myDevice": {}
            }
          }
        }
      }
    }
  }
}
```

### `J2` — Clic sur posticon d'élément {#j2}

Même structure que `J1`.

---

## Gestion des profils

### `PL` — Charger un profil {#pl}

```json
{
  "PL": {
    "m": {
      "Focus": {
        "profile": "myProfile"
      }
    }
  }
}
```

Le serveur répond avec un message `fl` (profil chargé) puis envoie les valeurs de propriétés mises à jour.

{{% notice style="note" title="Un `fc` transitoire précède `fl`" %}}
Le serveur envoie un message [`fc`]({{% relref "server-messages.fr.md" %}}#fs) (modifications non sauvegardées) juste avant `fl`, comme étape intermédiaire du chargement du profil, avant que les valeurs des propriétés ne changent réellement. Un client qui réagit à `fc` en affichant un indicateur « modifications non sauvegardées » le verra clignoter le temps d'un message et se corriger de lui-même dès que `fl` arrive juste après — c'est attendu, pas un bug.
{{% /notice %}}

---

### `PS` — Sauvegarder un profil {#ps}

```json
{
  "PS": {
    "m": {
      "Focus": {
        "profile": "myProfile"
      }
    }
  }
}
```

Le serveur répond avec un message `fs` (profil sauvegardé).

---

## Opérations sur les grilles

Les commandes de grille ciblent une propriété spécifique au sein d'un module. Toutes utilisent l'enveloppe `m` / `p`.

### `GC` — Créer une ligne de grille {#gc}

Ajoute une nouvelle ligne à la grille avec les valeurs d'éléments fournies.

```json
{
  "GC": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "e": {
              "target": "M31",
              "exposure": 120,
              "count": 10
            }
          }
        }
      }
    }
  }
}
```

Le serveur répond avec un message `gc` confirmant l'index de la nouvelle ligne.

{{% notice style="note" title="Applique chaque `ea` tel qu'il arrive — rien à se demander" %}}
Créer une ligne de grille applique d'abord les valeurs soumises aux éléments de base de la propriété, puis ajoute la ligne et émet `gc`. Ça peut prendre plusieurs messages `ea` (un par élément de base modifié, envoyés l'un après l'autre — soumettre `target`/`exposure`/`count` comme ci-dessus produit trois messages `ea` distincts avant le `gc` final), mais un client n'a jamais besoin de connaître ou de prévoir ce nombre : le serveur n'envoie jamais que le strict nécessaire pour garder le datastore du client exact, ni plus ni moins (voir [Principes d'architecture client]({{% relref "client-pattern.fr.md" %}})). Applique chaque message tel qu'il se présente, comme d'habitude, et le résultat est correct quel que soit le nombre de messages reçus.

Le seul effet visible : une propriété qui affiche à la fois ses éléments de base et sa grille (`showElts` et `showGrid` tous les deux actifs — combinaison rare) clignotera à travers ces états intermédiaires avant que la nouvelle ligne apparaisse. C'est le vrai état du datastore, pas un bug, et ça se résout tout seul — pas besoin de le filtrer ni de faire du polling pour le contourner.
{{% /notice %}}

---

### `GU` — Mettre à jour une ligne de grille {#gu}

Met à jour une ligne spécifique (index base zéro `i`) avec de nouvelles valeurs d'éléments.

```json
{
  "GU": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 1,
            "e": {
              "target": "M42",
              "exposure": 60
            }
          }
        }
      }
    }
  }
}
```

---

### `GD` — Supprimer une ligne de grille {#gd}

Supprime la ligne à l'index `i` (base zéro).

```json
{
  "GD": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 0
          }
        }
      }
    }
  }
}
```

---

### `GF` — Sélectionner une ligne de grille {#gf}

Demande au serveur de charger une ligne de la grille dans les éléments éditables de la propriété (utilisé lors du clic sur une ligne pour l'éditer).

```json
{
  "GF": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 2
          }
        }
      }
    }
  }
}
```

---

### `GH` — Monter une ligne de grille {#gh}

Déplace la ligne à l'index `i` d'une position vers le haut.

```json
{
  "GH": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 3
          }
        }
      }
    }
  }
}
```

---

### `GB` — Descendre une ligne de grille {#gb}

Déplace la ligne à l'index `i` d'une position vers le bas.

```json
{
  "GB": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 2
          }
        }
      }
    }
  }
}
```

---

### `GR` — Réinitialiser la grille {#gr}

Vide entièrement la grille d'une propriété (toutes les lignes supprimées) — contrairement à `GD` qui ne supprime qu'une ligne. Le serveur diffuse [`gr`]({{% relref "server-messages.fr.md" %}}#gr) en réponse.

```json
{
  "GR": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {}
        }
      }
    }
  }
}
```

Pas de champ `i` : `GR` cible la grille entière, pas une ligne particulière.

---

## Cycle de vie des modules

### `CL` — Charger une configuration {#cl}

Charge tous les modules d'une configuration sauvegardée (liste dans `controllerdata.availableconfs`, voir [Contrôleur]({{% relref "controller.fr.md" %}})), puis démarre les drivers de son équipement de la même façon que [`YE`](#indi) — voir [Setups de configuration]({{% relref "controller.fr.md" %}}#configuration-setups). Une configuration sans équipement défini ne démarre aucun driver, et le serveur journalise un avertissement à la place.

```json
{ "CL": { "name": "modules" } }
```

---

### `CS` — Sauvegarder la configuration courante {#cs}

Enregistre l'ensemble des modules actuellement chargés sous le nom donné (`GlobalDatastore` n'est jamais inclus).

```json
{ "CS": { "name": "modules" } }
```

`setup` (optionnel) est le setup de la configuration : une ligne `equipments` et deux lignes `optics`, par nom. Il est sauvegardé quand `equipment` n'est pas vide ; sans lui, le setup sauvegardé est conservé. Voir [Setups de configuration]({{% relref "controller.fr.md" %}}#configuration-setups).

```json
{ "CS": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `CD` — Supprimer une configuration sauvegardée {#cd}

Supprime une configuration sauvegardée (et son éventuel setup) de la base du serveur. Ne touche pas à ce qui est actuellement chargé/en cours d'exécution — seul l'enregistrement sauvegardé disparaît. Si la configuration supprimée était `controllerdata.currentconf`, ce champ est vidé (chaîne vide).

```json
{ "CD": { "name": "modules" } }
```

---

### `CE` — Créer une configuration vide {#ce}

Crée une nouvelle configuration sauvegardée sans aucun module — contrairement à `CS`, qui sauvegarde toujours ce qui est actuellement chargé, ceci écrit directement un enregistrement vide, pour pouvoir ensuite construire la configuration avec `CA` sans perturber ce qui tourne par ailleurs. Refusé (avec une erreur dans le journal serveur) si une configuration de ce nom existe déjà.

`setup`, même forme que celui de `CS`, est obligatoire : une configuration sans module n'existe que par son enregistrement de setup (`equipment`/`optic`/`guideoptic`), un `setup.equipment` non vide est donc requis — la requête est refusée sinon.

```json
{ "CE": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `CA` — Ajouter/mettre à jour un module d'une configuration {#ca}

Ajoute ou met à jour un module (`label`/`type`/`profile`, mêmes champs que `ML`/`availableconfs`) d'une configuration sauvegardée directement, sans la charger ni toucher à l'instance de module actuellement en cours d'exécution sous ce même label ailleurs. `label` et `type` sont obligatoires ; `profile` peut être vide.

```json
{ "CA": { "name": "Sim", "label": "guider", "type": "guider", "profile": "default" } }
```

---

### `CK` — Retirer un module d'une configuration {#ck}

Retire un module (par `label`) d'une configuration sauvegardée directement, même logique que `CA` ci-dessus.

```json
{ "CK": { "name": "Sim", "label": "guider" } }
```

---

### `CU` — Mettre à jour le setup d'une configuration {#cu}

Met à jour uniquement le setup `equipment`/`optic`/`guideoptic` d'une configuration sauvegardée (même forme que celui de `CS`), sans toucher à sa liste de modules ni à la session en cours. `setup.equipment` est obligatoire — la requête est refusée sinon, même règle que `CE`.

```json
{ "CU": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `ML` — Charger un module {#ml}

Demande au serveur de charger dynamiquement un module. Ces commandes visent le contrôleur : le payload n'utilise **pas** l'enveloppe `m`/`p`.

```json
{ "ML": { "lib": "focus", "label": "MyFocuser", "profile": "default" } }
```

| Champ | Description |
|---|---|
| `lib` | Bibliothèque du module, **sans** le préfixe `libost` (le serveur l'ajoute) : `focus` pour `libostfocus`. Les bibliothèques disponibles sont les clés de `controllerdata.libraries` |
| `label` | Libellé de cette instance ; le **nom du module** est ce libellé sans les espaces. Si un module de ce nom est déjà chargé, la demande est refusée |
| `profile` | Nom de profil à charger (optionnel) |

{{% notice style="warning" title="Ne pas passer telle quelle une clé de controllerdata.libraries" %}}
Les clés de `controllerdata.libraries` sont déjà préfixées (`libostfocus`, `libostdummy`...). Le serveur ajoute `libost` une nouvelle fois, sans condition : transmettre la clé telle quelle double le préfixe et échoue :

```json
{ "ML": { "lib": "libostdummy", "label": "MyDummy" } }
```
```
Error loading library MyDummy - Cannot load library libostlibostdummy: cannot open shared object file: No such file or directory
```

Retirer d'abord le préfixe `libost` de la clé (même transformation que celle sur laquelle s'appuie la convention de clé de `profiles`, voir [Données du contrôleur]({{% relref "controller.fr.md" %}})) :

```json
{ "ML": { "lib": "dummy", "label": "MyDummy" } }
```
{{% /notice %}}

---

### `MK` — Décharger un module {#mk}

Demande au serveur de décharger un module en cours d'exécution, désigné par son nom.

```json
{ "MK": { "name": "MyFocuser" } }
```

`GlobalDatastore` ne peut pas être déchargé : la demande est refusée (message d'erreur dans les logs).

---

### `MR` — Relire les bibliothèques de modules installées {#mr}

Demande au serveur de relire la description de chaque bibliothèque de module installée, puis de publier à nouveau `controllerdata.libraries`. Pas de contenu.

```json
{ "MR": {} }
```

Au démarrage, le serveur ne lit la description de chaque bibliothèque qu'une fois : elle est gardée dans sa base (table `MODULELIBS`), et relue seulement pour une bibliothèque nouvelle, modifiée (taille, date de modification), ou après une mise à jour du serveur ; une bibliothèque disparue est oubliée. `MR` les relit toutes, quoi que dise la base — pour une bibliothèque de module installée ou remplacée pendant que le serveur tourne, par exemple. Les modules déjà chargés ne sont pas touchés.

---

## Interroger un module

### `QY` — Interroger un module {#qy}

{{% notice style="warning" title="Communication inter-module, pas une fonctionnalité client" %}}
`QY`/`qa` existe avant tout pour qu'un module puisse poser une question à un autre module en interne (un module qui appelle `Basemodule::otherModuleQuery()`, qui passe par ce même mécanisme). Un client peut techniquement envoyer `QY` aussi — l'enveloppe est identique — mais il n'y a aujourd'hui aucun cas d'usage établi côté client. Documenté ici pour l'exhaustivité, et parce que ça comptera quand on documentera comment construire un module — pas comme quelque chose sur lequel un client devrait construire une fonctionnalité.
{{% /notice %}}

Mécanisme générique de requête/réponse propre à chaque module : poser à un module une question nommée avec des paramètres, recevoir une réponse nommée en retour via [`qa`]({{% relref "server-messages.fr.md" %}}#qa). Les noms de requête qu'un module comprend réellement (s'il en comprend) dépendent entièrement de ce module — le protocole ne définit que l'enveloppe. À noter : pas d'enveloppe `p` ici, `QY` cible le module lui-même, pas une de ses propriétés.

```json
{
  "QY": {
    "m": {
      "Sequencer": {
        "query": "profileduration",
        "params": { "profile": "default" }
      }
    }
  }
}
```

{{% notice style="note" title="Pas grand-chose à voir pour l'instant" %}}
Aujourd'hui seul le module `Sequencer` implémente une vraie réponse (`profileduration`), utilisée en interne par le module Planner. Aucun autre module livré ne répond de façon utile à une quelconque requête pour l'instant.
{{% /notice %}}

---

## Système de fichiers

### `FS` — Choisir le dossier surveillé {#fs}

Désigne le dossier dont le serveur publie la liste de fichiers (voir [Système de fichiers]({{% relref "controller.fr.md" %}}#fichiers)). Le chemin est **relatif au webroot** ; la chaîne vide désigne la racine.

```json
{ "FS": { "folder": "/Sequencer/gam Cyg/LIGHT/Luminance" } }
```

Le changement est **global au serveur** (tous les clients voient la nouvelle liste). Le chemin n'est pas validé : un dossier inexistant donne une liste vide.

### `FA` — Basculer un élément de la sélection d'export {#fa}

Ajoute ou retire un chemin du webroot (fichier ou dossier, même convention que `folders`/`files`) de la sélection d'export, globale au serveur (voir [Export de fichiers]({{% relref "controller.fr.md" %}}#file-export)).

```json
{ "FA": { "item": "/Sequencer/gam Cyg/LIGHT/Luminance", "selected": true } }
```

### `FC` — Vider la sélection d'export {#fc}

```json
{ "FC": {} }
```

### `FZ` — Zipper la sélection d'export {#fz}

Capture la sélection courante et démarre un nouveau job de zip. La sélection elle-même reste inchangée, donc un second `FZ` peut être envoyé immédiatement après pour un deuxième job, indépendant, à partir de la même sélection (ou d'une sélection ajustée depuis).

```json
{ "FZ": {} }
```

---

## Logs

### `LP` — Purger les messages de log {#lp}

Retire toutes les entrées de l'historique provenant d'un ou plusieurs émetteurs - un module, mais aussi un contexte non-module comme `CT` (Controller) ou `GlobalDatastore` lui-même. Le serveur répond en envoyant à chaque client connecté son propre message [`lr`]({{% relref "server-messages.fr.md" %}}#lr), fraîchement retraduit, avec l'historique restant complet - les clients remplacent entièrement leur propre liste de logs plutôt que de retirer eux-mêmes les entrées.

```json
{ "LP": { "sources": ["Focus", "CT"] } }
```

| Champ | Description |
|---|---|
| `sources` | Tableau de noms d'émetteurs (les mêmes chaînes que celles vues dans le champ `c` d'une entrée de log) dont les messages doivent être supprimés |

---

## Contrôle du serveur INDI embarqué {#indi}

`YA` à `YD`, ainsi que `YX`, `YQ`, `YW` et `YV`, ne sont disponibles que lorsque le serveur dispose d'une instance INDI embarquée. `YT` fait exception — voir plus bas.

| Commande | Description |
|---|---|
| `YA` | Démarrer le serveur INDI embarqué |
| `YZ` | Arrêter le serveur INDI embarqué |
| `YL` | Charger un driver INDI (`{"YL": {"driver": "<binary>"}}`) |
| `YR` | Recharger un driver INDI (`{"YR": {"driver": "<binary>"}}`) |
| `YS` | Arrêter un driver INDI (`{"YS": {"driver": "<binary>"}}`) |
| `YC` | Connecter le périphérique d'un driver INDI (`{"YC": {"driver": "<binary>"}}`) |
| `YD` | Déconnecter le périphérique d'un driver INDI (`{"YD": {"driver": "<binary>"}}`) |
| `YT` | Tuer par PID un process brut `indiserver`/`indi_*` au niveau OS (`{"YT": {"pid": <pid>}}`) |
| `YX` | Scanner le matériel USB connecté et démarrer tous les drivers correspondant à un périphérique connu (`{"YX": {}}`) |
| `YQ` | Lister les périphériques USB-série actuellement connectés, pour appairage manuel (`{"YQ": {}}`) |
| `YW` | Confirmer le driver d'un périphérique USB-série (`{"YW": {"key": "<pairingKey>", "port": "<devnode>", "binary": "<binary>"}}`) |
| `YV` | Supprimer l'appairage d'un périphérique USB-série (`{"YV": {"key": "<pairingKey>"}}`) |
| `YE` | Démarrer les drivers d'un équipement et connecter ses périphériques (`{"YE": {"name": "<nom de l'équipement>"}}`) |
| `YF` | Arrêter les drivers d'un équipement (`{"YF": {"name": "<nom de l'équipement>"}}`) |

`YA` et `YZ` n'ont pas de payload (`{"YA": {}}`). Pour `YL`, `YR`, `YS`, `YC` et `YD`, `driver` est le champ `binary` d'une entrée de `controllerdata.indidrivers`. Pour `YT`, `pid` est le champ `pid` d'une entrée de `controllerdata.systemwatcher.indiosprocesses`.

`YX`, `YQ`, `YW` et `YV` sont les commandes de détection automatique du matériel — voir [Détection automatique du matériel]({{% relref "controller.fr.md" %}}#hardware-auto-detect) pour la vue d'ensemble complète. En bref : `YX` n'a pas de payload et démarre le driver correspondant au matériel USB trouvé, exactement comme le ferait `YL`. `YQ` (pas de payload non plus) liste les périphériques USB-série dans `controllerdata.serialdevices`, car un adaptateur générique ne peut pas être identifié à partir de son seul vendor/product id. `YW` enregistre le driver d'un périphérique : `key` et `port` viennent des champs `pairingKey` et `devnode` de l'entrée correspondante de `controllerdata.serialdevices`, `binary` est choisi de la même façon que pour `YL`. `YV` annule un appairage fait par `YW`, uniquement avec `key` - il ne fait qu'oublier l'enregistrement, un driver déjà démarré pour ce périphérique continue de tourner (`YS` l'arrête séparément, si besoin).

`YE` et `YF` prennent le `name` d'une ligne de la grille `equipments` de GlobalDatastore. `YE` démarre le serveur INDI embarqué si besoin, démarre chaque driver de l'équipement l'un après l'autre et connecte ses périphériques. `YF` arrête ces drivers. L'équipement démarré est dans `controllerdata.activeequipment` — voir [Équipements]({{% relref "controller.fr.md" %}}#equipment-rigs).

{{% notice style="tip" title="YW règle aussi le port du périphérique avant sa connexion" %}}
Une fois que le driver démarré par `YW` enregistre son périphérique, le serveur règle sa propriété INDI `DEVICE_PORT` sur le port apparié avant toute connexion automatique — rien à faire côté client, c'est entièrement géré côté serveur.
{{% /notice %}}

{{% notice style="tip" title="Charger un driver connecte aussi son périphérique" %}}
`YL` démarre le process du driver. Quand son périphérique s'enregistre sur le bus, le serveur le connecte de lui-même (propriété INDI `CONNECTION.CONNECT`), puis lui demande de charger sa configuration sauvegardée. `YC`/`YD` restent disponibles pour connecter ou déconnecter à la main. Comme `YA`/`YZ`, `YC`/`YD` n'ont pas d'accusé de réception dédié (voir l'avertissement ci-dessus) : lire `controllerdata.indiactivedrivers[].connection` (`connected`, `connecting`, `disconnected`, `error`, `unknown`) pour savoir si chaque périphérique est connecté, et `controllerdata.indidriverstatus` pour le process du driver.
{{% /notice %}}

{{% notice style="warning" title="YT fonctionne même quand controllerdata.indiserver vaut N" %}}
Contrairement à toutes les autres commandes de ce tableau, `YT` ne dépend pas du fait que le serveur gère sa propre instance INDI embarquée - elle agit directement sur un process OS par PID, pas sur la comptabilité de drivers du serveur. C'est volontaire : c'est un outil de diagnostic/réparation destiné à nettoyer un process `indiserver`/`indi_*` isolé quelle que soit son origine, y compris un que le serveur n'a jamais démarré lui-même. Le serveur ne fait jamais confiance au PID reçu : il relit lui-même `/proc/<pid>/cmdline` et refuse de tuer tout ce dont le binaire n'est pas `indiserver` ou ne commence pas par `indi_`, indépendamment de l'étiquette envoyée par le client.
{{% /notice %}}

---

## Récapitulatif du contrôle d'accès

| Valeur grant serveur | Commandes autorisées |
|---|---|
| `grant-client: "1"` | Toutes les commandes |
| `grant-client: "0"` | `DU`, `LO`, `IL` uniquement |
| `grant-client: "-1"` | `LO` uniquement (authentification requise) |

Les commandes envoyées sans droits suffisants sont silencieusement ignorées par le serveur.
