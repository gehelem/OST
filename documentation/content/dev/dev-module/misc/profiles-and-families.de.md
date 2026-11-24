---
title: Profile und Familien, die C++-Seite
weight: 20
description: "Was PL/PS tatsächlich aufrufen, getCurrentProfile und die Leseseite von declareFamily"
---

[Profile]({{% relref "../basics/profiles.de.md" %}}) behandelt die `PL`/`PS`-Protokollereignisse aus der Sicht des Clients. Diese Seite behandelt denselben Mechanismus von innerhalb des Moduls aus — die tatsächlichen `Basemodule`-Methoden, die diese beiden Ereignisse letztlich aufrufen, und die paar zugehörigen Zugriffsmethoden.

## `PL`/`PS` sind nur `loadProfile()`/`saveProfile()` auf `this`

`Basemodule::onExternalEventBase()` — der erste Hook in der Ereigniskette (siehe [Die Ereigniskette]({{% relref "../basics/overview.de.md" %}})) — behandelt `PL`/`PS`, indem es diese beiden Methoden direkt auf sich selbst aufruft:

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

Kein Core-Modul ruft heute eine der beiden Methoden auf sich selbst auf — der obige Protokollweg deckt den Normalfall bereits ab (der Benutzer klickt im Frontend auf Laden/Speichern). Ein Modul würde sie nur direkt aufrufen für etwas, das das Protokoll nicht anbietet, z. B. stillschweigendes automatisches Speichern des aktuellen Zustands unter einem festen Namen durch einen internen Timer, oder das Laden eines benannten Presets als Reaktion auf eigene Logik statt auf einen Benutzerklick.

Der Controller hingegen ruft `loadProfile()` **auf anderen Modulen** von außen auf — einmal beim Start für den gemeinsamen globalen Datastore, und erneut jedes Mal, wenn ein Modul (neu) geladen wird und dabei bereits ein bestimmtes Profil ausgewählt ist:

```cpp
// src/controller.cpp
mGlobalDatastore->loadProfile("default");
...
mod->loadProfile(profile);
```

## `getCurrentProfile()`: welches Profil ist das gerade jetzt

Einfache Zugriffsmethode für den Namen, der zuletzt geladen oder gespeichert wurde — verwendet, wo immer ein Modul seine eigene Ausgabe mit dem Profil kennzeichnen muss, das sie erzeugt hat, statt `"default"` hart zu codieren oder es auszulassen:

```cpp
// src/modules/sequencer/sequencer.cpp, writeLiveSequenceStats()
QString profile = getCurrentProfile();
...
// written into sequence-report-<timestamp>.txt's header, and into
// sequence-history.json's per-run record
```

`getCurrentProfileChanged()` ist der zugehörige boolesche Begleiter — `true`, sobald sich seit dem letzten Laden/Speichern des Profils etwas geändert hat, `false` direkt danach. Kein Core-Modul liest ihn auf sich selbst; er existiert für den an das Frontend gesendeten Dump, damit die Oberfläche einen Hinweis auf ungespeicherte Änderungen zeigen kann:

```cpp
// libs/utils/modulejsondumper.cpp
profile["name"]    = mod->getCurrentProfile();
profile["changed"] = mod->getCurrentProfileChanged();
```

## `getFamilies()`/`hasFamily()`: die Leseseite von `declareFamily()`

[Fertige Familien]({{% relref "../indi-modules/families.de.md" %}}) zeigt `declareFamily()`/`defineMeAsXxx()` — wie ein Modul eine Fähigkeit bekanntgibt. `getFamilies()` (die vollständige `QStringList`) und `hasFamily(const QString &family)` (eine Ja/Nein-Prüfung) sind, wie das zurückgelesen wird. Im Core liest nur der Controller sie — um bei jedem Laden/Entladen eines Moduls die jeweilige Liste `family-<name>` von Werten zu pflegen:

```cpp
// src/controller.cpp
for (const QString &family : mod->getFamilies())
    ...
```

Kein Core-Modul ruft heute `getFamilies()`/`hasFamily()` auf sich selbst oder auf ein anderes Modul auf, aber beide sind öffentlich — ein Modul, das sich je nach seinen eigenen deklarierten Fähigkeiten unterschiedlich verhält (statt sich auf ein festes Flag wie `isFocuser()`/`isGuider()`/... zu verlassen, bereits beiläufig in [Fertige Familien]({{% relref "../indi-modules/families.de.md" %}}) erwähnt), würde auf `hasFamily("guiding")` zurückgreifen, statt es von Grund auf neu abzuleiten.
