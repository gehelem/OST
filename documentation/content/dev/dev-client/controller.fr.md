---
title: Contrôleur, GlobalDatastore et fichiers
weight: 30
description: "Ce qui n'est pas un module ordinaire : données du contrôleur, charge système, configurations, module GlobalDatastore, système de fichiers"
---

Cette page décrit ce qui sort du schéma « modules → propriétés → éléments » des pages précédentes : les **données du contrôleur**, le module central **`GlobalDatastore`** et le **système de fichiers** du serveur. Un client qui se limite à afficher les modules n'en a pas besoin ; un client qui veut offrir ce que propose une page de paramètres globaux (configurations, drivers INDI, charge du serveur, équipement, images) doit les traiter.

## Les données du contrôleur (`controllerdata`)

Le contrôleur est le composant du serveur qui charge les modules et pilote le serveur INDI embarqué. Il expose ses propres données dans le dump, sous la clé `controllerdata` (voir [`d`]({{% relref "server-messages.fr.md" %}}#d)), puis les tient à jour avec des messages [`uc`]({{% relref "server-messages.fr.md" %}}#uc).

| Clé | Contenu |
|---|---|
| `availableconfs` | Configurations de modules sauvegardées : objet `nom de configuration → liste de {modulelabel, moduletype, profilename}` |
| `currentconf` | Nom de la configuration courante |
| `banner` | Bannière du serveur (texte libre, option `--banner`) |
| `git` | Version du serveur : `Gitdate`, `Githash`, `Gitmessage`, `Gittag` |
| `libraries` | Bibliothèques de modules disponibles, un objet de métadonnées par bibliothèque — les clés sont **préfixées par `libost`** (`libostfocus`, `libostdummy`...) ; retirer ce préfixe avant de le passer à [`ML`]({{% relref "client-messages.fr.md" %}}#ml). Relues par [`MR`]({{% relref "client-messages.fr.md" %}}#mr) |
| `profiles` | Profils disponibles : objet `nom de bibliothèque transformé → liste de noms de profils` — voir la convention de clé ci-dessous |
| `indiserver` | `"N"` si le serveur INDI embarqué est désactivé (`--indiserver`) ; sinon `"U"` une fois son démarrage confirmé, `"D"` une fois qu'il ne l'est plus (échec au démarrage, plantage, ou arrêt) |
| `indidrivers` | Catalogue des drivers INDI déclarés dans les fichiers XML d'INDI : liste de `{binary, family, label, mdpd, manufacturer, version, installed}` — voir [Serveur INDI et drivers](#indi-server-and-drivers) |
| `indiactivedrivers` | Périphériques INDI présents, un élément par périphérique : liste de `{binary, family, label, name, onBus, connection, interfaces, driverExec, driverVersion, message, messageTime}` |
| `indidriverstatus` | État de chaque process de driver INDI, un élément par binaire de driver — voir [État des drivers](#indi-driver-status) |
| `activeequipment` | Équipement démarré avec `YE` : `{name, drivers, devices, unresolved, startedAt}` — voir [Équipements](#equipment-rigs) |
| `configurationsetups` | Setups de configuration sauvegardés : objet `nom de configuration → {equipment, optic, guideoptic}` — voir [Setups de configuration](#configuration-setups) |
| `serialdevices` | Périphériques USB-série actuellement connectés, pour appairage manuel de driver — voir [Détection automatique du matériel](#hardware-auto-detect) plus bas |
| `systemwatcher` | Charge du serveur, voir plus bas |
| `files`, `folders` | Copie de `d.files.files` et `d.files.folders`, voir [Système de fichiers](#fichiers) |
| `selecteditems` | Chemins du webroot actuellement sélectionnés pour export, voir [Export de fichiers](#file-export) |
| `zipjobs` | Jobs d'export (en cours et terminés), voir [Export de fichiers](#file-export) |

{{% notice style="warning" title="Clé de `profiles` : ni le nom de bibliothèque tel quel, ni `infos.template`" %}}
`profiles` est indexé par le **nom de bibliothèque** du module (la même chaîne passée comme `lib` à [`ML`]({{% relref "client-messages.fr.md" %}}#ml), c'est-à-dire la clé de `controllerdata.libraries` avec le préfixe `libost` retiré) — mais transformée : **première lettre en majuscule, le reste en minuscules** (`"focus"` → `"Focus"`, pas une simple capitalisation — un nom de bibliothèque contenant une autre majuscule serait quand même aplati, ex. un hypothétique `"myFocus"` → `"Myfocus"`). Cette clé n'est ni le nom d'instance/libellé du module, ni forcément identique à `infos.template` (les deux coïncident généralement en pratique, mais sont réglés indépendamment et rien dans le protocole ne le garantit).

Cette convention n'est documentée nulle part ailleurs et n'est pas imposée par le backend — elle a été rétro-ingénierée depuis la logique de recherche de Rooster lui-même. Deux clients indépendants construits uniquement à partir de cette doc s'y sont fait piéger (un sélecteur de profil se rendant vide en silence). Si tu as besoin de retrouver les profils disponibles d'un module, reproduis exactement cette transformation sur le nom de bibliothèque plutôt que de deviner.
{{% /notice %}}

{{% notice style="warning" title="`uc` : une clé par message, valeur remplacée en bloc" %}}
Un message `uc` porte **une seule clé** de `controllerdata`, et sa valeur remplace **entièrement** l'ancienne (pas de fusion). Un client qui ne lit que la première clé du payload (comme le fait Rooster) est donc correct tant que le serveur n'envoie qu'une clé par message, ce qui est le cas aujourd'hui.
{{% /notice %}}

### `systemwatcher` : charge du serveur {#systemwatcher-server-load}

Le serveur mesure sa propre charge à intervalle régulier et la diffuse à tous les clients. L'intervalle se règle avec l'option `--systemwatchinterval` (secondes, **10 par défaut** si absente ; ne peut plus être désactivé - `0` ou une valeur invalide retombe à 30s). Le message est un `uc` ordinaire, et la dernière valeur est aussi présente dans `controllerdata.systemwatcher` du dump.

```json
{
  "uc-update controller data": {
    "systemwatcher": {
      "cpu": { "load_1m": 10.42, "load_5m": 9.79, "load_15m": 4.51 },
      "ram": { "used_mb": 12194, "total_mb": 31941 },
      "disks": [
        { "device": "/dev/nvme0n1p2", "mountpoint": "/", "used_gb": 789.4, "total_gb": 915.3 }
      ],
      "network": [
        { "iface": "enp4s0", "rx_kbps": 16.27, "tx_kbps": 448.8 }
      ],
      "temperatures": [
        { "type": "Tctl", "temp_c": 75.375 }
      ],
      "indiosprocesses": [
        { "pid": 4821, "ppid": 1, "binary": "indiserver" },
        { "pid": 4830, "ppid": 4821, "binary": "indi_asi_ccd" }
      ]
    }
  }
}
```

| Champ | Signification |
|---|---|
| `cpu.load_1m` / `load_5m` / `load_15m` | **Charge moyenne** du système (comme `/proc/loadavg`), **pas un pourcentage d'utilisation** : 1.0 = un cœur saturé en moyenne |
| `ram.used_mb` / `total_mb` | Mémoire utilisée (total − disponible) et totale, en Mo |
| `disks[]` | Un élément par périphérique de stockage monté (`/dev/*`, hors `loop`) : `device`, `mountpoint`, `used_gb`, `total_gb` |
| `network[]` | Un élément par interface (hors `lo`) : débits `rx_kbps` / `tx_kbps` mesurés entre deux messages ; la première mesure d'une interface vaut 0 |
| `temperatures[]` | Capteurs matériels du processeur : `type`, `temp_c`. **La liste peut être vide** selon la machine (seuls les capteurs de type Intel `coretemp` et AMD `k10temp` sont lus) |
| `indiosprocesses[]` | Inventaire brut au niveau OS de chaque process `indiserver`/`indi_*` réellement en cours (`pid`, `ppid`, `binary`), orphelins ou dupliqués inclus — taskmanager de diagnostic, voir [Serveur INDI et drivers](#indi-server-and-drivers) plus bas |

{{% notice style="tip" title="Ne pas supposer que les tableaux sont remplis" %}}
`disks`, `network` et surtout `temperatures` peuvent être vides. Un client doit masquer la section correspondante plutôt que d'afficher un tableau vide. Le protocole ne donne pas le nombre de cœurs du serveur : une jauge de CPU ne peut donc pas être un vrai pourcentage, il faut afficher la valeur comme une charge.
{{% /notice %}}

## Configurations et cycle de vie des modules

Une **configuration** est un ensemble nommé de modules (bibliothèque, libellé, profil) que le serveur peut recharger d'un coup. La liste est dans `controllerdata.availableconfs`, la configuration active dans `controllerdata.currentconf`.

| Action | Commande | Détail |
|---|---|---|
| Charger une configuration | [`CL`]({{% relref "client-messages.fr.md" %}}#cl) | Charge tous les modules de la configuration |
| Sauvegarder la configuration courante | [`CS`]({{% relref "client-messages.fr.md" %}}#cs) | Sous le nom donné |
| Supprimer une configuration sauvegardée | [`CD`]({{% relref "client-messages.fr.md" %}}#cd) | Par nom - ne touche pas à ce qui est actuellement chargé |
| Créer une configuration sauvegardée vide | [`CE`]({{% relref "client-messages.fr.md" %}}#ce) | Setup obligatoire - sans module, contrairement à `CS` |
| Ajouter/mettre à jour un module d'une configuration sauvegardée | [`CA`]({{% relref "client-messages.fr.md" %}}#ca) | Modifie directement l'enregistrement sauvegardé, pas la session en cours |
| Retirer un module d'une configuration sauvegardée | [`CK`]({{% relref "client-messages.fr.md" %}}#ck) | Par label - idem, modifie directement l'enregistrement sauvegardé |
| Mettre à jour le setup d'une configuration sauvegardée | [`CU`]({{% relref "client-messages.fr.md" %}}#cu) | Équipement/optiques seulement, pas la liste de modules |
| Charger un module | [`ML`]({{% relref "client-messages.fr.md" %}}#ml) | Bibliothèque, libellé, profil optionnel |
| Décharger un module | [`MK`]({{% relref "client-messages.fr.md" %}}#mk) | Par nom de module |

Les modules effectivement chargés sont ceux du dump (`d.m`) ; ils apparaissent et disparaissent par [`aa`]({{% relref "server-messages.fr.md" %}}#aa) et [`dm`]({{% relref "server-messages.fr.md" %}}#dm). La configuration ne contient **jamais** `GlobalDatastore` (voir ci-dessous), qui est toujours présent.

{{% notice style="note" title="Une configuration démarre son équipement, pas une liste de drivers figée" %}}
`CL` démarre les drivers INDI dont a besoin l'équipement de la configuration, de la même façon que [`YE`]({{% relref "client-messages.fr.md" %}}#indi) — voir [Setups de configuration](#configuration-setups). Il n'y a plus d'instantané figé de drivers à maintenir en phase avec la liste des modules.
{{% /notice %}}

{{% notice style="note" title="Supprimer une configuration sauvegardée" %}}
[`CD`]({{% relref "client-messages.fr.md" %}}#cd) supprime une configuration sauvegardée (et son éventuel setup) de la base — sans toucher à ce qui est actuellement chargé/en cours d'exécution, seul l'enregistrement sauvegardé disparaît. Une configuration dont un client ne veut plus resterait sinon indéfiniment dans `controllerdata.availableconfs` (avant `CD`, elle ne pouvait être qu'écrasée sous le même nom par un autre `CS`).
{{% /notice %}}

{{% notice style="note" title="Éditer une configuration sauvegardée sans la charger" %}}
[`CE`]({{% relref "client-messages.fr.md" %}}#ce), [`CA`]({{% relref "client-messages.fr.md" %}}#ca), [`CK`]({{% relref "client-messages.fr.md" %}}#ck) et [`CU`]({{% relref "client-messages.fr.md" %}}#cu) construisent ou modifient directement en base la liste de modules ou le setup d'une configuration sauvegardée, indépendamment de `controllerdata.currentconf` et de ce qui est chargé en ce moment. `CS`/`CL` restent les seules commandes à toucher la session en cours - ces quatre-là ne démarrent, ne tuent et ne reconfigurent jamais un module en cours d'exécution, elles ne changent que ce que `CL` chargera plus tard.
{{% /notice %}}

### Setups de configuration (`configurationsetups`) {#configuration-setups}

Une configuration peut avoir un setup : l'équipement (une ligne de la grille `equipments` de GlobalDatastore), l'optique principale et l'optique de guidage (lignes de la grille `optics`) utilisées avec elle, par nom. Le serveur le garde dans la table `CONFIGURATIONSETUPS`, indexée par nom de configuration. Un équipement ne contient pas d'optique, car le même équipement sert avec plusieurs tubes : l'association appartient à la configuration.

`CS` sauvegarde le setup quand son champ optionnel `setup` a un `equipment` non vide ; sans lui, le setup sauvegardé sous ce nom est conservé. [`CU`]({{% relref "client-messages.fr.md" %}}#cu) le met à jour seul, sans sauvegarder la liste de modules de la session en cours. `CD` le supprime. Les configurations sauvegardées avant n'ont pas de setup.

```json
"configurationsetups": {
  "Sim": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" }
}
```

`CL` lit le setup de la configuration et démarre son équipement de la même façon que le ferait [`YE`]({{% relref "client-messages.fr.md" %}}#indi) (voir [Équipements](#equipment-rigs)) — une configuration sans équipement défini ne démarre aucun driver, et le serveur journalise un avertissement. Le setup ne change pas l'optique des modules chargés : cette partie reste purement descriptive, pour l'assistant de configuration du client web et le panneau des configurations.

### Serveur INDI et drivers {#indi-server-and-drivers}

Sauf si `controllerdata.indiserver` vaut `"N"`, le serveur pilote une instance INDI embarquée. Les commandes [`YA`/`YZ`/`YL`/`YR`/`YS`]({{% relref "client-messages.fr.md" %}}#indi) la démarrent, l'arrêtent et gèrent les drivers ; `controllerdata.indidrivers` donne le catalogue disponible et `controllerdata.indiactivedrivers` ce qui tourne. `binary` est la valeur à passer comme `driver` dans `YL`, `YR` et `YS`. `controllerdata.indidriverstatus` indique si chaque process de driver tourne réellement.

`controllerdata.indidrivers` est le catalogue, lu dans les fichiers XML d'INDI. Un élément par driver :

| Champ (`indidrivers[]`) | Signification |
|---|---|
| `label` | Nom du driver dans le catalogue, pour l'affichage |
| `binary` | Exécutable du driver, la valeur à passer comme `driver` dans `YL`, `YR` et `YS` |
| `family` | Groupe de périphériques INDI (`CCDs`, `Telescopes`, `Focusers`, `Filter Wheels`...) ; sert à regrouper les drivers par type de périphérique |
| `mdpd` | `true` si un seul process de ce binaire peut enregistrer plusieurs périphériques (« multiple devices per driver ») |
| `manufacturer` | Attribut `manufacturer` du driver dans le fichier XML, `""` si absent |
| `version` | Version du driver déclarée dans le fichier XML, `""` si absente |
| `installed` | `true` si le binaire est trouvé dans le `PATH` ou dans le dossier d'`indiserver`. Un élément à `false` est déclaré dans le XML mais ne peut pas être lancé |

`controllerdata.indiactivedrivers` a un élément par périphérique présent sur le bus INDI :

| Champ (`indiactivedrivers[]`) | Signification |
|---|---|
| `name` | Nom réel du périphérique sur le bus ; vaut `label` tant que le périphérique n'est pas enregistré. Un binaire mdpd peut enregistrer plusieurs périphériques, donc `name` et `label` peuvent différer |
| `label` | Nom dans le catalogue du driver lancé |
| `binary` | Exécutable du driver. Pour un périphérique qu'OST n'a pas lancé, rempli depuis `driverExec` dès qu'il est connu |
| `family` | Groupe de périphériques INDI, tiré de l'élément du catalogue pour `binary` |
| `onBus` | `true` dès que le périphérique est enregistré sur le bus. `false` pour l'entrée publiée quand OST démarre un driver : son `name` est alors le label du catalogue, souvent différent du vrai nom du périphérique. Ne choisissez ni n'enregistrez un nom de périphérique venant d'une entrée avec `onBus: false` |
| `connection` | `connected`, `connecting`, `disconnected`, `error` ou `unknown`, voir le tableau suivant |
| `interfaces` | Types de périphérique annoncés par le driver. Décodés depuis le masque de bits `DRIVER_INFO.DRIVER_INTERFACE` avec une table de noms fixe, dans l'ordre des bits : `telescope`, `ccd`, `guider`, `focuser`, `filter`, `dome`, `gps`, `weather`, `ao`, `dustcap`, `lightbox`, `detector`, `rotator`, `spectrograph`, `correlator`, `aux`, `output`, `input`, `power`, `imu`, `pac`. Les bits inconnus sont ignorés. `[]` tant que non connu |
| `driverExec` | Exécutable qui possède le périphérique (`DRIVER_INFO.DRIVER_EXEC`), `""` tant que non connu |
| `driverVersion` | Version du driver annoncée par le périphérique (`DRIVER_INFO.DRIVER_VERSION`), `""` tant que non connue |
| `message` | Dernier message envoyé par le périphérique, sans espaces autour, environ 200 caractères max, `""` si aucun |
| `messageTime` | Heure de `message`, ISO 8601 UTC, `""` si aucun |

`connection` vient de la propriété switch `CONNECTION` du périphérique :

| `connection` | Propriété `CONNECTION` |
|---|---|
| `connected` | `CONNECT` à On, état Ok ou Idle |
| `connecting` | État Busy |
| `error` | État Alert |
| `disconnected` | `CONNECT` à Off |
| `unknown` | Propriété pas encore reçue |

Un serveur plus ancien n'envoie pas les nouveaux champs. Un client doit accepter des éléments sans ces champs et les traiter comme inconnus.

{{% notice style="warning" title="YA/YZ/YL/YR/YS n'ont pas d'accusé de réception dédié" %}}
Aucune de ces commandes n'envoie de message de confirmation propre. Pour les drivers, lire [`indidriverstatus`](#indi-driver-status) : après `YL`/`YR` le driver passe à `starting`, puis à `running` quand son périphérique s'enregistre, à `nodevice` si le process tourne mais ne trouve pas de matériel, ou à `exited` si le process s'arrête. Après `YS` l'élément quitte la liste une fois le process et ses périphériques disparus. `indiactivedrivers[].connection` indique ensuite si chaque périphérique est connecté. `YA`/`YZ` ne produisent aucun `uc` propre, seulement des messages `l` (log) destinés à un humain ; lire plutôt `controllerdata.indiserver`, qui suit en direct l'état en service/arrêté du serveur embarqué (plantage compris).
{{% /notice %}}

### État des drivers (`indidriverstatus`) {#indi-driver-status}

`controllerdata.indidriverstatus` indique, pour chaque binaire de driver, si le process du driver tourne et a trouvé son matériel. Le serveur le construit à partir de trois sources : les process OS locaux (même scan que `indiosprocesses`), les drivers qu'OST a reçu l'ordre de lancer, et les périphériques présents dans `indiactivedrivers`. Un binaire est listé si au moins une de ces conditions est vraie : un process local le fait tourner, OST l'a lancé (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`, voir `requested`) et ne l'a pas arrêté depuis (`YS`, `YF`, `YZ`), ou un périphérique présent lui appartient.

```json
"indidriverstatus": [
  {
    "binary": "indi_simulator_ccd",
    "label": "CCD Simulator",
    "family": "CCDs",
    "state": "running",
    "pids": [12345],
    "devices": ["CCD Simulator"],
    "requested": true,
    "startedAt": "2026-12-10T12:00:00Z"
  }
]
```

| Champ (`indidriverstatus[]`) | Signification |
|---|---|
| `binary` | Exécutable du driver, la valeur à passer comme `driver` dans `YL`, `YR` et `YS` |
| `label` | Premier label du catalogue pour ce binaire, sinon le premier nom de périphérique, sinon `binary` |
| `family` | Première famille du catalogue pour ce binaire, `""` s'il n'est pas dans le catalogue |
| `state` | État du driver, voir le tableau suivant |
| `pids` | PID des process OS locaux qui font tourner ce binaire ; `[]` si aucun |
| `devices` | Noms de tous les éléments de `indiactivedrivers` de ce binaire (`indiactivedrivers[].name`), présents sur le bus ou pas encore. Peut être non vide dans tout état, par exemple `starting`, `nodevice` ou `duplicate` |
| `requested` | `true` si OST a reçu l'ordre de lancer ce driver (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`) et n'a reçu aucun `YS`/`YF`/`YZ` depuis. Un `YL` sur un driver qui tourne déjà le met aussi à vrai |
| `startedAt` | Heure de la demande de lancement, ISO 8601 UTC, `""` si `requested` est faux. Un `YL` sur un driver qui tourne déjà garde la valeur existante |

La première règle qui correspond donne l'état :

| `state` | Règle | Signification |
|---|---|---|
| `duplicate` | Plus d'un process local fait tourner ce binaire | Process dupliqués ; tuer ceux en trop avec `YT` |
| `running` | Au moins un de ses périphériques est enregistré sur le bus | Le driver tourne et expose son ou ses périphériques |
| `starting` | Lancé il y a moins de 30 s, pas `running` depuis cette demande, aucun périphérique sur le bus | Attendre |
| `nodevice` | Un process local tourne, aucun périphérique sur le bus | Le driver tourne mais n'a pas trouvé de matériel (débranché, mauvais port, droits) |
| `exited` | Lancé, aucun process, aucun périphérique sur le bus | Le driver s'est arrêté sans `YS` (plantage, bibliothèque manquante, erreur matérielle) |
| `nodevice` | Tout autre cas : non lancé, aucun process, un périphérique listé dans `indiactivedrivers` mais absent du bus | Périphérique connu mais absent du bus |

Un périphérique de `indiactivedrivers` qui n'est pas encore enregistré sur le bus ne compte pas pour `running`. Une fois qu'un driver lancé a atteint `running`, il ne revient jamais à `starting`, même dans sa fenêtre de 30 s : si ses périphériques quittent le bus, il passe à `nodevice` ou `exited`. Ceci est remis à zéro par `YS`, `YR`, `YZ`, ou un lancement qui démarre vraiment un nouveau process. Quand un driver lancé s'arrête, ses périphériques sont retirés de `indiactivedrivers`, donc `devices` vaut `[]` pour un élément `exited`.

La liste est triée par `family`, puis par `label`. Le serveur la recalcule à chaque tick du `systemwatcher`, quand un périphérique s'enregistre sur le bus ou le quitte, quand la liste des périphériques de `indiactivedrivers` change (une mise à jour de `connection`, `interfaces`, `driverExec`, `driverVersion` ou `message` seule ne la déclenche pas), toutes les 2 s tant qu'au moins un driver est `requested`, quand un driver est lancé, arrêté ou rechargé, quand la connexion au bus INDI est perdue et quand le serveur INDI est arrêté. Il n'envoie un `uc` que si la liste diffère de la dernière envoyée.

Quand un driver lancé passe à `exited`, le serveur écrit un avertissement une seule fois dans le log. Un client traite cet état avec les commandes existantes, aucune nouvelle commande n'est nécessaire :

- `YL` avec ce `binary` relance le driver ;
- `YS` avec ce `binary` retire l'élément : il remet `requested` à faux, et comme il ne reste ni process ni périphérique, l'élément quitte la liste.

L'arrêt du serveur INDI (`YZ`) remet tous les `requested` à faux. La perte de la connexion au bus INDI ne les change pas.

Un serveur plus ancien n'envoie pas cette clé. Un client peut alors construire un élément `running` par `binary` à partir de `indiactivedrivers`.

### Équipements (`activeequipment`) {#equipment-rigs}

Un équipement est un groupe de lignes de la grille `equipments` de GlobalDatastore partageant le même `name` : une ligne par périphérique, chacune avec un `device` (un nom de périphérique INDI, ou un binaire de driver quand `role` vaut `driver`) et un `role` (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, ou `driver` pour un binaire de driver en plus, non lié à un périphérique). Deux lignes peuvent partager le même rôle - par ex. deux caméras sur le même équipement, chacune sur son propre tube. Un équipement ne contient pas d'optique : une configuration associe un équipement à ses optiques (voir [Setups de configuration](#configuration-setups)).

[`YE`]({{% relref "client-messages.fr.md" %}}#indi) démarre un équipement par son nom. Le serveur :

1. trouve le binaire du driver de chaque ligne : pour une ligne `driver`, son `device` est déjà le binaire ; pour toute autre ligne, le binaire du périphérique en ligne, son `DRIVER_EXEC`, le binaire utilisé par ce périphérique la dernière fois qu'il était en ligne (le serveur garde nom de périphérique → binaire dans sa base, à partir de `DRIVER_EXEC`), l'entrée du catalogue dont le label correspond au nom du périphérique (même règle que pour les drivers mdpd), puis le seul binaire du catalogue du type du rôle dont le fabricant commence le nom du périphérique (ex. « ToupTek ATR2600C » → `indi_toupcam_ccd`, label du catalogue « Toupcam ») ;
2. démarre le serveur INDI embarqué s'il ne tourne pas (pas quand `indiserver` vaut `"N"`) ;
3. démarre les drivers. Tant qu'un driver mdpd n'a pas encore enregistré son périphérique, les drivers mdpd suivants attendent ; les autres drivers démarrent tout de suite ;
4. connecte chaque périphérique de l'équipement quand il s'enregistre, et connecte les périphériques déjà sur le bus qui ne sont pas connectés.

Un seul équipement est démarré à la fois. À chaque `YE`, les drivers de l'équipement démarré dont la nouvelle liste n'a pas besoin sont libérés, aussi quand le même équipement est redémarré après une modification de sa ligne. [`YF`]({{% relref "client-messages.fr.md" %}}#indi) libère les drivers d'un équipement ; pour un équipement qui n'est pas celui démarré, les drivers utilisés par l'équipement démarré sont gardés. Libérer un driver l'arrête, ou déconnecte ses périphériques quand `indiserver` vaut `"N"`. `YZ` efface aussi l'équipement démarré.

Un nom de périphérique sans driver trouvé (le périphérique n'est pas sur le bus et son nom ne correspond à aucun label du catalogue, ce qui arrive avec certains drivers mdpd) est listé dans `unresolved` et journalisé comme avertissement. Ajoutez son binaire de driver dans sa propre ligne avec le rôle `driver` pour corriger.

```json
"activeequipment": {
  "name": "Sim rig",
  "drivers": ["indi_simulator_ccd", "indi_simulator_telescope"],
  "devices": ["CCD Simulator", "Telescope Simulator"],
  "unresolved": [],
  "startedAt": "2026-12-10T12:00:00Z"
}
```

| Champ (`activeequipment`) | Signification |
|---|---|
| `name` | Nom de l'équipement démarré, `""` si aucun |
| `drivers` | Binaires des drivers démarrés pour l'équipement |
| `devices` | Noms des périphériques de l'équipement (chaque nom une fois) |
| `unresolved` | Noms de périphériques sans driver trouvé |
| `startedAt` | Heure du `YE`, ISO 8601 UTC, `""` si aucun équipement n'est démarré |

`YE` et `YF` n'envoient pas d'accusé de réception : lisez `activeequipment` pour l'équipement, `indidriverstatus` pour les drivers et `indiactivedrivers[].connection` pour les périphériques. `CL` et `YX` utilisent la même file de démarrage : seuls les drivers mdpd s'attendent entre eux, les autres démarrent tout de suite. L'assistant de configuration ajoute une ligne `driver` pour les drivers des périphériques qui y ont été choisis (rotateurs, caches et autres accessoires compris), pour que `YE` les lance même avant que leurs périphériques soient sur le bus.

{{% notice style="warning" title="Les modifications de grille ne sont gardées qu'après une sauvegarde du profil" %}}
Les grilles `equipments`, `optics` et `locations` font partie du profil de GlobalDatastore. `GC`, `GU` et `GD` ne changent que la mémoire du serveur. Envoyez `PS` sur GlobalDatastore (profil `default`) pour garder la modification après un redémarrage. Le panneau des équipements et l'assistant de configuration du client web l'envoient après leurs propres modifications.
{{% /notice %}}

### Détection automatique du matériel {#hardware-auto-detect}

Deux mécanismes complémentaires, réutilisant tous deux le même chemin de démarrage de driver que `YL`, permettent à un client de démarrer des drivers INDI pour le matériel connecté sans que l'utilisateur ait à les choisir un par un dans le catalogue.

**Niveau 1 — matériel USB connu.** [`YX`]({{% relref "client-messages.fr.md" %}}#indi) inspecte les périphériques USB actuellement connectés et compare le vendor/product id de chacun aux fichiers de règles udev déjà installés sur la machine (le paquet SDK du fabricant, ou le paquet indi-3rdparty/INDIGO lui-même) — pas une liste que le serveur maintient lui-même, si bien qu'un nouveau modèle de caméra ou un nouvel id d'accessoire est pris en compte dès que ce paquet est mis à jour, sans qu'une mise à jour du serveur soit nécessaire. Une poignée de fabricants sans règle utilisable par produit (leur propre règle udev n'accordant les permissions qu'au niveau du fabricant) retombent à la place sur un driver par défaut codé en dur. Démarrer un candidat dont le matériel réel n'est pas présent est sans danger — rien ne s'enregistre, et démarrer un driver déjà lancé est sans effet.

**Niveau 2 — périphériques USB-série.** Le vendor/product id d'un adaptateur USB-série générique ne dit rien de ce qui y est réellement raccordé, donc ce second volet est un appairage manuel effectué une fois par périphérique : `controllerdata.serialdevices` (renseigné par [`YQ`]({{% relref "client-messages.fr.md" %}}#indi), sans payload) liste chaque `/dev/ttyUSB*`/`/dev/ttyACM*` actuellement connecté, avec un champ `knownBinary` déjà renseigné pour tout ce qui a déjà été appairé. Pour une entrée non appairée, un client demande à l'utilisateur de quel driver il s'agit et envoie [`YW`]({{% relref "client-messages.fr.md" %}}#indi) avec le `pairingKey` et le `devnode` de cette entrée ; le serveur démarre le driver immédiatement et mémorise l'appairage, indexé par le numéro de série USB propre à l'adaptateur quand il en a un programmé, sinon par son chemin physique de port — dans les deux cas, pas `/dev/ttyUSBx` lui-même, dont la stabilité n'est pas garantie d'un redémarrage à l'autre. Un périphérique appairé est ensuite résolu automatiquement à chaque `YX` ultérieur, exactement comme le matériel de niveau 1. [`YV`]({{% relref "client-messages.fr.md" %}}#indi) annule un appairage avec `key` seul, de la même façon que [`CD`]({{% relref "client-messages.fr.md" %}}#cd) supprime une configuration sauvegardée : seul l'enregistrement disparaît, un driver déjà démarré pour ce périphérique continue de tourner.

| Champ (`serialdevices[]`) | Signification |
|---|---|
| `devnode` | Le chemin du périphérique (`/dev/ttyUSBx`, `/dev/ttyACMx`) |
| `pairingKey` | Identifiant stable à renvoyer comme `key` de `YW` |
| `vendorId` / `productId` | Les ids USB propres à la puce de l'adaptateur — identifient l'adaptateur, pas ce qui y est raccordé |
| `manufacturer` / `product` | Les chaînes USB propres à l'adaptateur, pour l'affichage |
| `knownBinary` | Le driver auquel ce périphérique a déjà été appairé, vide si aucun pour l'instant |

{{% notice style="tip" title="YW règle aussi le port du périphérique avant sa connexion" %}}
Une fois que le driver démarré par `YW` enregistre son périphérique sur le bus, le serveur règle sa propriété INDI `DEVICE_PORT` sur le port apparié avant toute connexion automatique — rien à faire côté client, c'est entièrement géré côté serveur.
{{% /notice %}}

### Taskmanager de diagnostic (`indiosprocesses` / `YT`)

`controllerdata.systemwatcher.indiosprocesses` (voir [`systemwatcher`](#systemwatcher-server-load) plus haut) est un inventaire brut, au niveau OS, de chaque process `indiserver`/`indi_*` réellement en cours, rafraîchi à chaque tick du `systemwatcher` quel que soit `controllerdata.indiserver`. Il vient en complément de `indiactivedrivers`, pas à sa place : `indiactivedrivers` est au niveau du bus, un élément par **nom** de périphérique distinct, donc incapable de distinguer deux process OS dupliqués exposant le même périphérique — `indiosprocesses` le peut, puisqu'il liste des triplets bruts `pid`/`ppid`/`binary`.

[`YT`]({{% relref "client-messages.fr.md" %}}#indi) tue l'un de ces process par PID. Elle est volontairement disponible quelle que soit la valeur de `controllerdata.indiserver`, que le process tué soit ou non celui que le serveur a lui-même démarré ou récupéré — voir l'avertissement sur `YT` dans Messages Client → Serveur pour la re-vérification du PID côté serveur. Un kill ne demande pas de resynchronisation explicite : quand un process de driver meurt, `indiserver` signale ses périphériques comme disparus, et `indiactivedrivers` et `indidriverstatus` sont mis à jour à partir de là. Si le process tué était l'`indiserver` suivi par le serveur, `controllerdata.indiserver` repasse immédiatement à `"D"`.

## Le module `GlobalDatastore` {#globaldatastore}

`GlobalDatastore` est un module **comme les autres dans le dump** (`d.m.GlobalDatastore`, avec propriétés, éléments, grilles, profils), mais son rôle est central :

- il est créé par le serveur **avant tous les autres modules** et **toujours présent** : `MK` sur lui est refusé, et il n'est jamais inclus dans une configuration ;
- il porte le **référentiel partagé de l'équipement**, que tous les autres modules consultent : optiques, emplacements, équipements (jeux d'appareils) et serveurs INDI.

Ses grilles servent de source à des listes de choix (LOV) du même nom, présentes dans `d.lovs` (`optics`, `locations`, `equipments`, `servers`) et reconstruites à chaque modification de la grille - `equipments` à partir du `name` de chaque ligne, elle liste donc les noms d'équipements même si plusieurs lignes en partagent maintenant un. Une LOV statique `equipmentroles`, non liée à une grille, liste les valeurs de rôle (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, `driver`). Les autres modules s'en servent ainsi : choisir une optique remplit la focale et le diamètre, choisir un emplacement remplit latitude, longitude et altitude, choisir un jeu d'équipements résout les périphériques de l'équipement par rôle (voir [Équipements](#equipment-rigs)).

Propriétés exposées :

| Propriété | Rôle |
|---|---|
| `devices` | Jeu d'équipements et GPS sélectionnés (`equipments`, `gps`) |
| `devicesactions` | Boutons : connecter/déconnecter les appareils, charger les configurations (`condevs`, `discondevs`, `loadconfs`) |
| `server` | Hôte et port du serveur INDI (`host`, `port`) |
| `serveractions` | Boutons : connecter/déconnecter le serveur INDI (`conserv`, `disconserv`) |
| `startup` | Cases à cocher de démarrage automatique (`indiatstart`, `devatstart`, `confsatstart`) |
| `equipments` | Grille des jeux d'équipements |
| `locations` | Grille des emplacements (icônes `refresh` = lire le GPS, `add` = ajouter la ligne courante) |
| `optics` | Grille des optiques |
| `servers` | Grille des serveurs INDI |

Toutes ses propriétés se manipulent avec les messages standard (`SV`, `SA`, `GC`…, `I3`/`I4` sur `locations`) ; un client générique les affiche comme n'importe quel module. Rooster les présente dans un onglet dédié de sa page de paramètres, en retenant les propriétés qui ont un profil (`hasprofile`) et en les regroupant par `level1`/`level2`.

## Système de fichiers {#fichiers}

Le serveur publie la liste des fichiers produits (images, séquences, archives) dans le dossier `--webroot`, sans que le client ait à les interroger. Ce mécanisme est indépendant des modules.

### Dans le dump : `d.files`

```json
"files": {
  "folders": ["", "/Allsky", "/Sequencer/gam Cyg/LIGHT/Luminance"],
  "files": ["/image1.jpeg", "/rapport.txt"],
  "selectedfolder": "/home/gilles/ostmedia"
}
```

| Champ | Contenu |
|---|---|
| `folders` | **Tous** les sous-dossiers du webroot, récursivement, chemins relatifs au webroot commençant par `/`. La racine est la chaîne vide `""`. Non trié. |
| `files` | Les fichiers **du seul dossier sélectionné** (pas récursif), chemins relatifs au webroot commençant par `/`. Tous les fichiers, sans filtre d'extension. |
| `selectedfolder` | Le dossier sélectionné, en **chemin absolu du système de fichiers du serveur** (et non relatif). |

Il n'y a ni pagination ni limite de taille : sur un webroot très rempli, la liste peut être longue.

### Choisir le dossier : `FS`

[`FS`]({{% relref "client-messages.fr.md" %}}#fs) désigne le dossier à surveiller et dont on veut la liste de fichiers. Le serveur ne surveille le **contenu** que d'**un seul** dossier à la fois ; l'arbre des dossiers (`folders`) est lui suivi indépendamment, voir plus bas.

{{% notice style="warning" title="Le dossier sélectionné est global au serveur" %}}
Il n'y a pas de dossier par client : un `FS` change la liste de fichiers vue par **tous** les clients connectés. Un client ne doit pas s'en servir pour une simple navigation « locale » si d'autres clients sont susceptibles d'être connectés.

Le chemin **est validé** : la cible doit exister et rester à l'intérieur du webroot (pas d'échappement via `../`). Une requête invalide est rejetée côté serveur (journalisée, sans changement d'état) — elle ne renvoie pas silencieusement une liste vide.
{{% /notice %}}

Un `FS` réussi remplace la liste de fichiers en bloc : le client reçoit un seul message [`uc`]({{% relref "server-messages.fr.md" %}}#uc) `files` avec la liste complète du nouveau dossier, pas un flot de `af`/`df` — sélectionner un dossier n'est pas une mutation du système de fichiers, rien n'a été réellement ajouté ou supprimé. Il n'y a **pas** de message annonçant le nouveau `selectedfolder`, qui n'existe que dans le dump.

### Arbre des dossiers vs fichiers du dossier sélectionné

`folders` (l'arbre récursif complet) et `files` (le contenu du dossier sélectionné) n'ont pas la même portée :

| | Portée | Mises à jour en direct |
|---|---|---|
| `folders` / `ad` / `dd` | **Tout le webroot**, récursivement — indépendant du dossier sélectionné | Toujours, quelle que soit la sélection `FS` en cours |
| `files` / `af` / `df` | **Le dossier sélectionné uniquement** | Seulement pour les changements du dossier désigné par le dernier `FS` |

Un dossier créé ou supprimé n'importe où dans le webroot est signalé en direct via `ad`/`dd` même si aucun client ne l'a actuellement sélectionné. Un fichier créé ou supprimé n'est signalé via `af`/`df` que s'il concerne le dossier que le `FS` d'un client a sélectionné en dernier — `files`/`af`/`df` ne disent rien du contenu des autres dossiers, un client doit y faire un `FS` pour le savoir.

### Mises à jour : `af` / `df` / `ad` / `dd`

Quand l'arbre des dossiers ou le contenu du dossier sélectionné change réellement, le serveur envoie un message par chemin concerné — la valeur est le chemin brut lui-même, sans être enveloppé dans un objet ou un tableau :

```json
{ "af": "/Sequencer/gam Cyg/LIGHT/Luminance/img_001.FITS" }
{ "df": "/rapport.txt" }
{ "ad": "/Sequencer/nouvelle cible" }
```

| Clé | Signification |
|---|---|
| `af` | Fichier apparu dans le dossier sélectionné |
| `df` | Fichier disparu du dossier sélectionné |
| `ad` | Sous-dossier apparu n'importe où dans le webroot |
| `dd` | Sous-dossier disparu n'importe où dans le webroot |

Chaque message porte exactement un chemin (N fichiers = N messages) — voir [`af`/`df`/`ad`/`dd`]({{% relref "server-messages.fr.md" %}}#af) pour la référence complète. Un renommage est signalé comme une suppression suivie d'une création : le serveur compare une liste avant/après, il ne détecte pas les renommages en tant que tels.

Après les messages par chemin, le serveur envoie des [`uc`]({{% relref "server-messages.fr.md" %}}#uc) `files` et/ou `folders` avec la liste complète mise à jour — mais seulement pour celle des deux qui a réellement changé lors de ce passage, jamais de façon inconditionnelle. Un client peut donc soit appliquer les événements par chemin au fil de l'eau, soit simplement remplacer sa (ses) liste(s) avec le(s) `uc` correspondant(s).

### Construire l'URL d'un fichier {#building-a-file-url}

Les chemins de `files` sont relatifs au webroot et commencent par `/`. L'URL d'un fichier est l'URL de base des médias du serveur (`http(s)://hostname/ostmedia/`, voir la note « URLs media » du [Modèle de données]({{% relref "structure.fr.md" %}})) suivie du chemin. Attention au `/` initial : le concaténer à une base qui se termine déjà par `/` donne un double `//`.

### Ce que ne fait pas l'événement

Le serveur détecte l'**ajout, la suppression et le renommage** de fichiers, pas la modification du contenu d'un fichier existant : une image réécrite sous le même nom ne produit aucun événement. C'est le cas des images de prévisualisation des modules, dont l'URL reste identique à chaque prise de vue : un client doit ajouter un paramètre de cache-busting (`?t=` + horodatage) quand il recharge une image après une mise à jour de sa propriété.

## Export de fichiers {#file-export}

Une sélection de chemins du webroot (fichiers et/ou dossiers, même convention que `folders`/`files` ci-dessus), globale au serveur, qui peut être zippée puis téléchargée - indépendante de la navigation dossiers/fichiers ci-dessus, et de tout module.

| Commande | Effet |
|---|---|
| [`FA`]({{% relref "client-messages.fr.md" %}}#fa) | Ajouter/retirer un chemin de la sélection |
| [`FC`]({{% relref "client-messages.fr.md" %}}#fc) | Vider la sélection |
| [`FZ`]({{% relref "client-messages.fr.md" %}}#fz) | Capturer la sélection et démarrer un nouveau job de zip |

`controllerdata.selecteditems` (une simple liste de chemins) suit la sélection courante, mise à jour à chaque `FA`/`FC`. Elle reste inchangée par `FZ`, donc un second job, indépendant, peut être démarré immédiatement à partir de la même sélection ou d'une sélection ajustée.

`controllerdata.zipjobs` est la liste des jobs d'export, en cours et terminés :

```json
"zipjobs": [
  { "id": "3", "state": "running", "link": "", "createdat": 1731600000000 },
  { "id": "2", "state": "done", "link": "/exports/export-2.zip", "createdat": 1731599000000 }
]
```

| Champ | Contenu |
|---|---|
| `id` | Identifiant du job, unique pour la durée de vie du serveur |
| `state` | `running`, `done` ou `error` |
| `link` | Chemin relatif au webroot de l'archive terminée, voir [Construire l'URL d'un fichier](#building-a-file-url) - vide jusqu'à `done` |
| `createdat` | Horodatage en millisecondes depuis l'epoch, au démarrage du job |

{{% notice style="tip" title="Pas de message dédié à la fin d'un job" %}}
Comme `YA`/`YZ` pour le serveur INDI embarqué, il n'y a pas d'accusé de réception dédié à la fin d'un job, au-delà de la mise à jour `uc` `zipjobs` qui se trouve porter son nouveau `state` - un client qui surveille un job doit relire `zipjobs` dans son ensemble à chaque changement, pas seulement ce qui a déclenché la mise à jour.
{{% /notice %}}

{{% notice style="note" title="Les jobs terminés ne sont pas encore nettoyés" %}}
L'entrée d'un job et son archive restent présentes indéfiniment une fois `done` - il n'y a pas encore d'expiration ni de suppression manuelle. Des exports volumineux ou répétés s'accumulent dans `/exports` comme n'importe quel autre contenu du webroot.
{{% /notice %}}
