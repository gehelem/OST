---
title: Installation par script
weight: 5
description: "Installer ou mettre à jour OST sur n'importe quel système supporté avec un seul script"
---

{{% notice style="tip" title="Idéal pour les débutants" %}}
Vous n'avez jamais utilisé de ligne de commande Linux ? Cette page est
faite pour vous. La seule compétence nécessaire est de savoir ouvrir un
terminal et y coller du texte.
{{% /notice %}}

Un script unique, `ostserver-setup.sh`, installe tout ce qui est
nécessaire sur une seule machine : le back-end OST, l'interface web,
nginx, INDI, `astrometry.net` et la documentation que vous êtes en
train de lire. Le même script gère aussi les mises à jour ultérieures —
voir [Mise à jour ultérieure](#mise-à-jour-ultérieure) ci-dessous.

---

## Avant de commencer

Vous avez besoin de :

- Une **installation vierge** de l'un des systèmes ci-dessous — rien
  d'autre n'est à faire au préalable, le script se charge lui-même de
  ses prérequis.
- **Un accès à cette machine** : soit directement, avec un clavier et
  un écran, soit en SSH depuis un autre ordinateur. Dans les deux cas,
  il vous faut un compte pouvant utiliser `sudo`.

| Système | D'où vient le paquet OST |
|---|---|
| Ubuntu 24.04 LTS « Noble » (amd64) | GitLab |
| Ubuntu 26.04 LTS « Resolute » (amd64) | GitLab, ou le PPA Launchpad — à votre choix, le script vous le demande |
| Ubuntu 26.04 LTS « Resolute » (arm64 — Raspberry Pi) | PPA Launchpad |
| Fedora (amd64) | GitLab |
| Arch Linux (amd64) | GitLab |

{{% notice style="note" title="Autre chose ?" %}}
Vous utilisez un système différent (une autre distribution, une
version d'Ubuntu non prise en charge, Raspberry Pi OS...) ? Le script
vérifie cela pour vous et s'arrête avec un message clair s'il ne
reconnaît pas votre système - aucun risque qu'il fasse n'importe quoi.
Voir plutôt l'[Installation manuelle]({{% relref "manual.fr.md" %}}).
{{% /notice %}}

---

## 1. Télécharger le script

Ouvrez un terminal (directement sur la machine, ou en SSH), puis
copiez la commande ci-dessous, collez-la, et appuyez sur Entrée :

```bash
wget https://gitlab.ostserver.fr/ost/ostserver/-/raw/main/ostserver-setup.sh
```

Rien ne s'affiche à l'écran si tout fonctionne — c'est normal. Un
nouveau fichier, `ostserver-setup.sh`, existe maintenant dans votre
dossier courant.

---

## 2. Exécuter le script

```bash
chmod +x ostserver-setup.sh
./ostserver-setup.sh
```

Voici ce à quoi vous attendre, dans l'ordre :

1. Il vous indique quel système il a détecté, et vous prévient d'abord
   s'il remarque quelque chose déjà présent sur la machine qui vaut la
   peine d'être signalé (une installation OST existante, nginx déjà
   présent pour autre chose...). Rien n'est encore modifié à ce stade.
2. Il demande **d'emblée** tout ce dont il a besoin, en une seule fois
   — quelle source de paquet (quand il y a un choix), quelle version,
   quoi installer (une installation complète, une installation
   minimale back-end uniquement, ou le choix des composants un par
   un), et s'il faut ajouter des fichiers d'index `astrometry.net`
   supplémentaires pour les configurations à longue focale. Un écran
   bleu gère chaque question : **flèches** pour se déplacer, **Espace**
   pour cocher/décocher, **Tab** puis **Entrée** pour confirmer. Si
   vous n'êtes pas sûr pour les fichiers d'index, laissez tout
   décoché — vous pourrez toujours les ajouter plus tard (voir
   [Mise à jour ultérieure](#mise-à-jour-ultérieure)).
3. À partir de là, il travaille entièrement seul — vous n'avez pas
   besoin de le surveiller. Il peut demander **votre mot de passe**
   une fois, au début (`sudo`, pour installer des paquets système) ;
   ensuite, il reste authentifié pour le reste de l'exécution, même si
   une étape prend du temps (compiler un paquet sur Arch, ou un gros
   téléchargement, peuvent vraiment prendre plusieurs minutes).
4. Des messages de progression défilent pendant le téléchargement et
   l'installation. C'est normal et cela peut prendre quelques minutes
   selon votre connexion Internet.

À la toute fin, il affiche deux adresses, par exemple :

```
Web UI: http://192.168.1.42/
Documentation: http://192.168.1.42/documentation/
```

{{% notice style="note" title="Votre propre langue" %}}
Le script parle anglais, français, allemand, espagnol et italien,
selon la langue déjà configurée sur votre système. Rien à configurer.
{{% /notice %}}

---

## 3. Ouvrir l'interface web

Ouvrez la première adresse (`Web UI: ...`) dans un navigateur web,
depuis n'importe quel appareil sur le même réseau local que la machine
sur laquelle vous venez d'installer OST. Vous devriez voir l'interface
OST.

---

## Mise à jour ultérieure

Exécutez exactement le même script, sur la même machine, chaque fois
que vous voulez mettre à jour. Il reconnaît qu'il a déjà configuré
cette machine, affiche un rapide récapitulatif de ce qui est installé,
et rafraîchit le paquet au lieu de reposer toutes les questions — la
seule chose qu'il redemande, c'est si vous voulez ajouter d'autres
fichiers d'index `astrometry.net`.

```bash
./ostserver-setup.sh
```

Si vous n'avez plus le fichier, téléchargez-le à nouveau de la même
façon qu'à l'étape 1 — exécuter une ancienne copie fonctionne toujours,
mais vous obtenez les derniers correctifs en le récupérant à nouveau
au préalable.

---

{{% notice style="info" title="Besoin de plus de contrôle ?" %}}
Ce script fait des choix raisonnables à votre place (SSL désactivé,
arborescence de dossiers standard, nginx comme serveur web). Si vous
avez besoin d'autre chose, voir plutôt l'[Installation manuelle]({{%
relref "manual.fr.md" %}}) — même résultat, mais chaque étape est
expliquée et ajustable.
{{% /notice %}}
