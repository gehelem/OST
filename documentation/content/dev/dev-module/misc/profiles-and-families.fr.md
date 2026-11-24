---
title: Profils et familles, côté C++
weight: 20
description: "Ce que PL/PS appellent réellement, getCurrentProfile, et le côté lecture de declareFamily"
---

[Les profils]({{% relref "../basics/profiles.fr.md" %}}) couvre les événements de protocole `PL`/`PS` du point de vue du client. Cette page couvre le même mécanisme vu de l'intérieur du module — les méthodes `Basemodule` réellement appelées par ces deux événements, et la poignée d'accesseurs apparentés.

## `PL`/`PS` ne sont que `loadProfile()`/`saveProfile()` sur `this`

`Basemodule::onExternalEventBase()` — le premier hook de la chaîne d'événements (voir [La chaîne d'événements]({{% relref "../basics/overview.fr.md" %}})) — traite `PL`/`PS` en appelant ces deux méthodes directement sur lui-même :

```cpp
// libs/basemodule.cpp, onExternalEventBase()
if (this->loadProfile(o["profile"].toString()))
    ...
if (this->saveProfile(o["profile"].toString()))
    ...
```

```cpp
bool saveProfile(const QString &pProfileName);
bool loadProfile(const QString &pProfileName);
```

Aucun module du cœur n'appelle l'un ou l'autre sur lui-même aujourd'hui — le chemin de protocole ci-dessus couvre déjà le cas normal (l'utilisateur cliquant charger/sauvegarder dans le frontend). Un module ne les appellerait directement que pour quelque chose que le protocole n'offre pas, par exemple auto-sauvegarder silencieusement l'état courant sous un nom fixe sur un timer interne, ou charger un préréglage nommé en réaction à sa propre logique plutôt qu'à un clic utilisateur.

Le contrôleur, lui, appelle `loadProfile()` **sur d'autres modules** depuis l'extérieur — une fois au démarrage pour le datastore global partagé, et à nouveau chaque fois qu'un module est (re)chargé avec un profil déjà choisi :

```cpp
// src/controller.cpp
mGlobalDatastore->loadProfile("default");
...
mod->loadProfile(profile);
```

## `getCurrentProfile()` : quel est ce profil, à cet instant

Simple accesseur pour le nom du dernier profil chargé ou sauvegardé — utilisé partout où un module doit estampiller sa propre sortie avec le profil qui l'a produite, plutôt que de coder en dur `"default"` ou de l'omettre :

```cpp
// src/modules/sequencer/sequencer.cpp, writeLiveSequenceStats()
QString profile = getCurrentProfile();
...
// written into sequence-report-<timestamp>.txt's header, and into
// sequence-history.json's per-run record
```

`getCurrentProfileChanged()` est le booléen compagnon — vrai dès que quelque chose a changé depuis le dernier chargement/sauvegarde du profil, faux juste après l'un ou l'autre. Aucun module du cœur ne le lit sur lui-même ; il existe pour le dump envoyé au frontend, afin que l'UI puisse afficher un indicateur de modifications non sauvegardées :

```cpp
// libs/utils/modulejsondumper.cpp
profile["name"]    = mod->getCurrentProfile();
profile["changed"] = mod->getCurrentProfileChanged();
```

## `getFamilies()`/`hasFamily()` : le côté lecture de `declareFamily()`

[Familles prêtes à l'emploi]({{% relref "../indi-modules/families.fr.md" %}}) montre `declareFamily()`/`defineMeAsXxx()` — comment un module annonce une capacité. `getFamilies()` (la `QStringList` complète) et `hasFamily(const QString &family)` (une vérification oui/non) permettent de relire cette information. Dans le cœur, seul le contrôleur la lit — pour maintenir chaque liste `family-<name>` de valeurs au fil des chargements et déchargements de modules :

```cpp
// src/controller.cpp
for (const QString &family : mod->getFamilies())
    ...
```

Aucun module du cœur n'appelle aujourd'hui `getFamilies()`/`hasFamily()` sur lui-même ou sur un autre module, mais les deux sont publics — un module dont le comportement dépend de ses propres capacités déclarées (plutôt que d'un drapeau fixe `isFocuser()`/`isGuider()`/... déjà mentionné en passant dans [Familles prêtes à l'emploi]({{% relref "../indi-modules/families.fr.md" %}})) ferait appel à `hasFamily("guiding")` plutôt que de le redériver de zéro.
