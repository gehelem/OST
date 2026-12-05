---
title: Déboguer un plantage
weight: 32
description: "Installer les symboles de debug, activer les core dumps et analyser un plantage avec gdb"
---

`ostserver` et `ostserver-complete` sont livrés sans informations de debug (le binaire est allégé pour garder le paquet léger). Un paquet séparé, `ostserver-dbgsym`, contient ces informations extraites dans des fichiers indexés par build-id — le même mécanisme que les paquets `-dbgsym` automatiques de Debian. Installez-le quand vous avez besoin d'une vraie pile d'appels lisible après un plantage, plutôt qu'une suite d'adresses `??`.

---

## 1. Installer ostserver-dbgsym

Téléchargez-le depuis la même source que `ostserver`/`ostserver-complete`, avec la même convention de nom `<paquet>_<canal>_<suffixe>` (voir [Installation manuelle]({{% relref "manual.fr.md" %}})) :

```bash
DEB=ostserver-dbgsym_latest_2604_amd64.deb   # Ubuntu 26.04 (Resolute)
# DEB=ostserver-dbgsym_latest_2404_amd64.deb # Ubuntu 24.04 (Noble)
# DEB=ostserver-dbgsym_latest_2204_amd64.deb # Ubuntu 22.04 (Jammy)

wget "https://gitlab.ostserver.fr/api/v4/projects/1/packages/generic/latest/latest/${DEB}"
sudo apt install -y "./${DEB}"
```

{{% notice style="warning" title="Doit correspondre exactement à votre version installée" %}}
Les symboles de debug sont associés à un binaire par build-id, pas par nom — une version différente ne résout rien du tout. Si vous suivez une version précise plutôt que `latest`, téléchargez le paquet dbgsym de cette même version, et réinstallez-le à chaque mise à jour d'`ostserver`/`ostserver-complete`.
{{% /notice %}}

{{% notice style="note" title="Installé depuis le PPA Launchpad ?" %}}
Cette page couvre le paquet téléchargé depuis GitLab. Le PPA Launchpad produit ses propres symboles de debug via le mécanisme automatique de ddebs d'Ubuntu, publié séparément du PPA principal — non couvert ici.
{{% /notice %}}

`ostserver-dbgsym` est volumineux (il ne contient *que* des informations de debug) et n'est utile que pendant une investigation active — `sudo apt remove ostserver-dbgsym` une fois terminé.

---

## 2. Autoriser les core dumps pour le service

Par défaut, un `ostserver` qui plante peut ne laisser aucune trace exploitable. Le plus simple est `systemd-coredump`, puisque `ostserver` tourne déjà comme service systemd :

```bash
systemctl status systemd-coredump.socket
```

S'il n'est pas installé :

```bash
sudo apt install systemd-coredump
```

Puis autorisez explicitement le service lui-même à produire un dump :

```bash
sudo systemctl edit ostserver.service
```

Ajoutez :

```ini
[Service]
LimitCORE=infinity
```

Enregistrez, puis rechargez et redémarrez :

```bash
sudo systemctl daemon-reload
sudo systemctl restart ostserver
```

---

## 3. Lancer le processus à la main (pour reproduire un plantage en direct)

Pour attraper un plantage au moment où il se produit plutôt que d'attendre, arrêtez le service et relancez le même binaire avec les mêmes arguments sous `gdb`, avec le même utilisateur :

```bash
sudo systemctl stop ostserver

sudo -u ostserver bash -c '
  grep -v "^[[:space:]]*#" "$HOME/.ost/ostserver.parms" 2>/dev/null \
    | grep -v "^[[:space:]]*$" \
    | xargs -d "\n" gdb --args /usr/bin/ostserver
'
```

Ceci réutilise exactement le même mécanisme d'analyse des arguments que `ostserver.service` lui-même (voir [Gérer le service ostserver]({{% relref "service.fr.md" %}})), pour que ce lancement manuel se comporte comme le vrai service. Dans `gdb` :

```
(gdb) run
```

Reproduisez le plantage. Une fois qu'il survient :

```
(gdb) bt full
```

Une fois terminé, redémarrez le vrai service :

```bash
sudo systemctl start ostserver
```

---

## 4. Analyser un plantage déjà survenu

Avec `systemd-coredump` installé (étape 2), chaque plantage est capturé automatiquement — rien d'autre à configurer :

```bash
coredumpctl list ostserver
coredumpctl debug ostserver
```

`coredumpctl debug` ouvre directement `gdb` sur le dernier dump, avec les symboles résolus automatiquement depuis `ostserver-dbgsym` par build-id. À partir de là :

```
(gdb) bt full
(gdb) thread apply all bt
```

{{% notice style="tip" title="Pas de systemd-coredump ?" %}}
Sans lui, un plantage ne laisse un fichier core que si `ulimit -c` l'autorise et que `kernel.core_pattern` pointe vers un emplacement sensé — ouvrez alors directement ce fichier :

```bash
gdb /usr/bin/ostserver /chemin/vers/le/fichier-core
```

`gdb` retrouve le fichier `.debug` correspondant sous `/usr/lib/debug/.build-id/` de la même façon, sans option supplémentaire.
{{% /notice %}}

C'est la sortie de `bt full` (ou `thread apply all bt` pour un plantage multi-thread) qui vaut la peine d'être conservée — c'est elle qu'il faut joindre à un rapport de bug.
