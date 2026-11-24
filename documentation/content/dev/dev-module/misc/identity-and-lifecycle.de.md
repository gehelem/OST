---
title: Identität, Start und Plattenplatz
weight: 10
description: "getWebroot, getMinFreePercent, getClassName und der Startup-Hook onAfterInit"
---

Dieses Kapitel hat, anders als die beiden vorherigen, kein einziges durchgängiges Beispielmodul: Jedes Thema unten ist ein eigenständiges `Basemodule`-/`IndiModule`-Hilfsmittel, gezeigt anhand der Verwendung durch ein echtes Core-Modul (`src/modules/...`) — nicht die pädagogische `hello*`-Serie.

## `getWebroot()`: wohin ein Modul seine eigenen Dateien schreibt

Jede Datei, die ein Modul dem Frontend zeigt (ein Vorschau-JPEG, ein gespeichertes FITS, ein Archivordner), liegt unter demselben Webroot, ein Unterordner pro Modul:

```cpp
// src/modules/allsky/allsky.cpp
QDir dir;
dir.mkdir(getWebroot() + "/" + getModuleName());
dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder);
dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder + "/images");
```

`getModuleName()` (der Name dieser Instanz, nicht ihrer Klasse — siehe [Typ, Template und Familie]({{% relref "../basics/types.de.md" %}})) verhindert, dass zwei Instanzen derselben Modulklasse auf der Platte kollidieren. `Navigator` folgt demselben Muster für seine eigene Live-Vorschau:

```cpp
// src/modules/navigator/navigator.cpp
atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + ".jpeg", quality);
```

(`atomicSaveJpeg()` selbst wird in [Ein Live-Vorschaubild bereitstellen]({{% relref "live-preview-frame.de.md" %}}) behandelt.)

## `getMinFreePercent()`: die Volllauf-Sicherung, die jedes Capture-Modul wiederholt

Ein Frame auf eine fast volle Platte zu schreiben ist ein echter Fehlerfall, kein hypothetischer — mehrere Core-Module sichern sich dagegen mit genau derselben Prüfung unmittelbar vor dem Schreiben ab:

```cpp
// src/modules/sequencer/sequencer.cpp, newBLOB()
QStorageInfo storage(mCurrentFolder);
qint64 freeBytes  = storage.bytesFree();
qint64 totalBytes = storage.bytesTotal();
if (totalBytes > 0 && freeBytes * 100 / totalBytes < getMinFreePercent())
{
    logWarning("Sequencer: disk too full (%1 MB free, threshold %2%) — FITS not saved: %3",
    {freeBytes / (1024 * 1024), getMinFreePercent(), mCurrentFolder});
}
```

`Allsky` und `Dofassistant` wiederholen vor ihren eigenen Speichervorgängen dasselbe Paar `QStorageInfo`/`getMinFreePercent()`. Der Schwellwert selbst (ein Prozentsatz, keine absolute Größe) wird serverweit vom Controller gesetzt — ein Modul ruft nie das passende `setMinFreePercent()` auf, sondern liest nur.

## `getClassName()`: Speicherung pro Typ, unabhängig vom Namen der Instanz

`getClassName()` liefert den tatsächlichen C++-/Bibliothekstyp des Moduls (`"Sequencer"`, `"Focus"`...) — die Identität, auf die sich Profile und typbezogen gespeicherte Daten stützen — niemals den Instanznamen (`getModuleName()`) oder das Anzeige-Template (siehe [Typ, Template und Familie]({{% relref "../basics/types.de.md" %}})). `Sequencer` nutzt es, um das *gespeicherte* Profil einer anderen Instanz nachzuschlagen, ohne es zu laden, damit ein Planner nach der Dauer einer Sequenz fragen kann, unabhängig davon, welches Profil gerade aktiv ist:

```cpp
// src/modules/sequencer/sequencer.cpp, onModuleQuery()
QJsonObject obj;
if (getDbProfile(getClassName(), params["profile"].toString(), obj))
{
    // obj is this profile's own stored JSON, as last saved — not the
    // live datastore, and not necessarily the profile currently loaded.
    ...
}
```

## `onAfterInit()`: läuft einmal, direkt nach der Konstruktion — und muss die Elternmethode aufrufen

`IndiModule::onAfterInit()` implementiert tatsächlich `indiatstart`/`devatstart`/`confsatstart` ([Mit einem Gerät verbinden]({{% relref "../indi-modules/connecting.de.md" %}})) — die einmalige Verbindung zum INDI-Server und/oder seinen Geräten, direkt nach der Instanziierung des Moduls (`Controller::loadModule()`), nie erneut bei einem späteren manuellen Reconnect. Ein Modul, das einen eigenen einmaligen Startschritt braucht, überschreibt es ebenfalls, **muss** dabei aber zuerst die Implementierung der Elternklasse aufrufen — sonst findet die Startverbindung für dieses Modul stillschweigend nicht mehr statt:

```cpp
// src/modules/allsky/allsky.cpp
void Allsky::onAfterInit(void)
{
    IndiModule::onAfterInit();
    checkArchives();
};
```

```cpp
// src/modules/parkmanager/parkmanager.cpp
void Parkmanager::onAfterInit(void)
{
    IndiModule::onAfterInit();
}
```

Die Überschreibung von `Parkmanager` tut nichts weiter als diesen Aufruf der Elternmethode — sie existiert nur, damit jemand, der nachschaut, "was beim Start passiert", eine explizite, auffindbare Überschreibung vorfindet, statt sich zu fragen, ob das Verhalten vergessen wurde.

{{% notice style="info" title="Hier nicht behandelt: killMe, sendDump, getModuleInfo, getAvailableModuleLibs, getHelpContent, setMinFreePercent" %}}
Diese liegen ebenfalls auf `Basemodule`, sind aber die eigene API des **Controllers** zur Verwaltung einer Modulinstanz von außen (sie auflisten, ihre Metadaten abfragen, sie entladen, den oben genannten Plattenschwellwert setzen) — kein Core-Modul ruft sie je auf sich selbst auf. Sie gehören zur Controller-/Architekturseite der Dokumentation, nicht zu "was ein Modul tun kann", was der Umfang dieses Kapitels ist.
{{% /notice %}}
