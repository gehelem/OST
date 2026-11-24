---
title: Profili e famiglie, il lato C++
weight: 20
description: "Cosa chiamano davvero PL/PS, getCurrentProfile, e il lato di lettura di declareFamily"
---

[Profili]({{% relref "../basics/profiles.it.md" %}}) tratta gli eventi di protocollo `PL`/`PS` dal punto di vista del client. Questa pagina copre lo stesso meccanismo visto dall'interno del modulo — i metodi `Basemodule` effettivamente chiamati da quei due eventi, e la manciata di accessori collegati.

## `PL`/`PS` sono solo `loadProfile()`/`saveProfile()` su `this`

`Basemodule::onExternalEventBase()` — il primo hook della catena di eventi (vedi [La catena degli eventi]({{% relref "../basics/overview.it.md" %}})) — gestisce `PL`/`PS` chiamando questi due metodi direttamente su se stesso:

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

Nessun modulo del core chiama oggi l'uno o l'altro su se stesso — il percorso di protocollo sopra già copre il caso normale (l'utente che clicca carica/salva nel frontend). Un modulo li chiamerebbe direttamente solo per qualcosa che il protocollo non offre, per esempio salvare automaticamente e silenziosamente lo stato corrente con un nome fisso su un timer interno, o caricare un preset con nome in risposta alla propria logica piuttosto che a un clic dell'utente.

Il controller, invece, chiama `loadProfile()` **su altri moduli** dall'esterno — una volta all'avvio per il datastore globale condiviso, e di nuovo ogni volta che un modulo viene (ri)caricato con un profilo specifico già scelto:

```cpp
// src/controller.cpp
mGlobalDatastore->loadProfile("default");
...
mod->loadProfile(profile);
```

## `getCurrentProfile()`: quale profilo è questo, in questo momento

Semplice accessore per il nome caricato o salvato per ultimo — usato ovunque un modulo debba timbrare il proprio output con il profilo che lo ha prodotto, piuttosto che codificare `"default"` in modo fisso o ometterlo:

```cpp
// src/modules/sequencer/sequencer.cpp, writeLiveSequenceStats()
QString profile = getCurrentProfile();
...
// written into sequence-report-<timestamp>.txt's header, and into
// sequence-history.json's per-run record
```

`getCurrentProfileChanged()` è il booleano complementare — vero non appena qualcosa è cambiato da quando il profilo è stato caricato/salvato l'ultima volta, falso subito dopo l'uno o l'altro. Nessun modulo del core lo legge su se stesso; esiste per il dump inviato al frontend, così la UI può mostrare un indicatore di modifiche non salvate:

```cpp
// libs/utils/modulejsondumper.cpp
profile["name"]    = mod->getCurrentProfile();
profile["changed"] = mod->getCurrentProfileChanged();
```

## `getFamilies()`/`hasFamily()`: il lato di lettura di `declareFamily()`

[Famiglie pronte all'uso]({{% relref "../indi-modules/families.it.md" %}}) mostra `declareFamily()`/`defineMeAsXxx()` — come un modulo annuncia una capacità. `getFamilies()` (la `QStringList` completa) e `hasFamily(const QString &family)` (un controllo sì/no) sono il modo in cui questo viene letto di nuovo. Nel core, solo il controller lo legge — per mantenere ogni lista `family-<name>` di valori mentre i moduli si caricano e si scaricano:

```cpp
// src/controller.cpp
for (const QString &family : mod->getFamilies())
    ...
```

Nessun modulo del core chiama oggi `getFamilies()`/`hasFamily()` su se stesso o su un altro modulo, ma entrambi sono pubblici — un modulo che si comporta diversamente in base alle proprie capacità dichiarate (piuttosto che su un flag fisso `isFocuser()`/`isGuider()`/..., già menzionato di passaggio in [Famiglie pronte all'uso]({{% relref "../indi-modules/families.it.md" %}})) ricorrerebbe a `hasFamily("guiding")` piuttosto che ricavarlo di nuovo da zero.
