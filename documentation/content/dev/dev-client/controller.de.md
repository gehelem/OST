---
title: Controller, GlobalDatastore und Dateien
weight: 30
description: "Was kein gewöhnliches Modul ist: Controller-Daten, Systemlast, Konfigurationen, das Modul GlobalDatastore, Dateisystem"
---

Diese Seite beschreibt, was aus dem Schema „Module → Properties → Elemente“ der vorherigen Seiten herausfällt: die **Controller-Daten**, das zentrale Modul **`GlobalDatastore`** und das **Dateisystem** des Servers. Ein Client, der sich darauf beschränkt, Module anzuzeigen, braucht sie nicht; ein Client, der das anbieten will, was eine Seite mit globalen Einstellungen bietet (Konfigurationen, INDI-Treiber, Serverlast, Ausrüstung, Bilder), muss sie verarbeiten.

## Die Controller-Daten (`controllerdata`)

Der Controller ist die Komponente des Servers, die die Module lädt und den eingebetteten INDI-Server steuert. Er stellt seine eigenen Daten im Dump unter dem Schlüssel `controllerdata` bereit (siehe [`d`]({{% relref "server-messages.de.md" %}}#d)) und hält sie anschließend mit [`uc`]({{% relref "server-messages.de.md" %}}#uc)-Nachrichten aktuell.

| Schlüssel | Inhalt |
|---|---|
| `availableconfs` | Gespeicherte Modulkonfigurationen: Objekt `Konfigurationsname → Liste von {modulelabel, moduletype, profilename}` |
| `currentconf` | Name der aktuellen Konfiguration |
| `banner` | Banner des Servers (Freitext, Option `--banner`) |
| `git` | Version des Servers: `Gitdate`, `Githash`, `Gitmessage`, `Gittag` |
| `libraries` | Verfügbare Modulbibliotheken, ein Metadatenobjekt pro Bibliothek — Schlüssel sind **mit `libost` präfigiert** (`libostfocus`, `libostdummy`...); das Präfix vor der Übergabe an [`ML`]({{% relref "client-messages.de.md" %}}#ml) entfernen. Neu eingelesen durch [`MR`]({{% relref "client-messages.de.md" %}}#mr) |
| `profiles` | Verfügbare Profile: Objekt `transformierter Bibliotheksname → Liste von Profilnamen` — siehe die Schlüsselkonvention unten |
| `indiserver` | `"N"`, wenn der eingebettete INDI-Server deaktiviert ist (`--indiserver`); andernfalls `"U"`, sobald er bestätigt läuft, `"D"`, sobald er es nicht mehr tut (Start fehlgeschlagen, abgestürzt oder gestoppt) |
| `indidrivers` | Katalog der in den INDI-XML-Dateien deklarierten INDI-Treiber: Liste von `{binary, family, label, mdpd, manufacturer, version, installed}` — siehe [INDI-Server und Treiber](#indi-server-and-drivers) |
| `indiactivedrivers` | Vorhandene INDI-Geräte, ein Element pro Gerät: Liste von `{binary, family, label, name, onBus, connection, interfaces, driverExec, driverVersion, message, messageTime}` |
| `indidriverstatus` | Zustand jedes INDI-Treiberprozesses, ein Element pro Treiber-Binary — siehe [Treiberstatus](#indi-driver-status) |
| `activeequipment` | Mit `YE` gestartete Ausrüstung: `{name, drivers, devices, unresolved, startedAt}` — siehe [Ausrüstungen](#equipment-rigs) |
| `configurationsetups` | Gespeicherte Konfigurations-Setups: Objekt `Konfigurationsname → {equipment, optic, guideoptic}` — siehe [Konfigurations-Setups](#configuration-setups) |
| `serialdevices` | Aktuell angeschlossene USB-Seriell-Geräte, für manuelles Treiber-Pairing — siehe [Automatische Hardware-Erkennung](#hardware-auto-detect) unten |
| `systemwatcher` | Serverlast, siehe unten |
| `files`, `folders` | Kopie von `d.files.files` und `d.files.folders`, siehe [Dateisystem](#fichiers) |
| `selecteditems` | Aktuell für den Export ausgewählte Webroot-Pfade, siehe [Dateiexport](#file-export) |
| `zipjobs` | Export-Aufträge (laufend und abgeschlossen), siehe [Dateiexport](#file-export) |

{{% notice style="warning" title="`profiles`-Schlüssel: weder der rohe Bibliotheksname noch `infos.template`" %}}
`profiles` wird über den **Bibliotheksnamen** des Moduls indiziert (derselbe String, der als `lib` an [`ML`]({{% relref "client-messages.de.md" %}}#ml) übergeben wird, also der Schlüssel in `controllerdata.libraries` ohne das `libost`-Präfix) — allerdings transformiert: **erster Buchstabe groß, der Rest klein** (`"focus"` → `"Focus"`, keine einfache Großschreibung des ersten Buchstabens — ein Bibliotheksname mit einem weiteren Großbuchstaben würde trotzdem eingeebnet, z. B. ein hypothetisches `"myFocus"` → `"Myfocus"`). Dieser Schlüssel ist weder der Instanzname/das Label des Moduls, noch notwendigerweise identisch mit `infos.template` (beide stimmen in der Praxis meist überein, werden aber unabhängig gesetzt, und nichts im Protokoll garantiert eine Übereinstimmung).

Diese Konvention ist sonst nirgends dokumentiert und wird vom Backend nicht erzwungen — sie wurde aus Roosters eigener Lookup-Logik zurückentwickelt. Zwei unabhängige, allein aus dieser Dokumentation gebaute Clients sind darüber gestolpert (eine Profilauswahl, die stillschweigend leer blieb). Wer die verfügbaren Profile eines Moduls nachschlagen will, sollte genau diese Transformation auf den Bibliotheksnamen anwenden, statt zu raten.
{{% /notice %}}

{{% notice style="warning" title="`uc`: ein Schlüssel pro Nachricht, Wert wird komplett ersetzt" %}}
Eine `uc`-Nachricht trägt **einen einzigen Schlüssel** von `controllerdata`, und ihr Wert ersetzt den alten **vollständig** (keine Zusammenführung). Ein Client, der nur den ersten Schlüssel des Payloads liest (wie es Rooster tut), ist daher korrekt, solange der Server nur einen Schlüssel pro Nachricht sendet — was heute der Fall ist.
{{% /notice %}}

### `systemwatcher`: Serverlast {#systemwatcher-server-load}

Der Server misst seine eigene Last in regelmäßigen Abständen und sendet sie an alle Clients. Das Intervall wird mit der Option `--systemwatchinterval` eingestellt (Sekunden, **Standard 10** bei fehlender Angabe; kann nicht mehr deaktiviert werden - `0` oder ein ungültiger Wert fällt auf 30s zurück). Die Nachricht ist ein gewöhnliches `uc`, und der letzte Wert steht auch in `controllerdata.systemwatcher` des Dumps.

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

| Feld | Bedeutung |
|---|---|
| `cpu.load_1m` / `load_5m` / `load_15m` | **Durchschnittliche Systemlast** (wie `/proc/loadavg`), **kein Auslastungsprozentsatz**: 1.0 = im Mittel ein ausgelasteter Kern |
| `ram.used_mb` / `total_mb` | Belegter Speicher (gesamt − verfügbar) und Gesamtspeicher, in MB |
| `disks[]` | Ein Element pro eingehängtem Speichergerät (`/dev/*`, ohne `loop`): `device`, `mountpoint`, `used_gb`, `total_gb` |
| `network[]` | Ein Element pro Schnittstelle (ohne `lo`): Raten `rx_kbps` / `tx_kbps`, gemessen zwischen zwei Nachrichten; der erste Messwert einer Schnittstelle ist 0 |
| `temperatures[]` | Hardware-Sensoren des Prozessors: `type`, `temp_c`. **Die Liste kann je nach Rechner leer sein** (nur Sensoren vom Typ Intel `coretemp` und AMD `k10temp` werden gelesen) |
| `indiosprocesses[]` | Roher OS-Level-Bestand jedes tatsächlich laufenden `indiserver`-/`indi_*`-Prozesses (`pid`, `ppid`, `binary`), verwaiste und doppelte eingeschlossen — Diagnose-Taskmanager, siehe [INDI-Server und Treiber](#indi-server-and-drivers) unten |

{{% notice style="tip" title="Nicht davon ausgehen, dass die Arrays gefüllt sind" %}}
`disks`, `network` und vor allem `temperatures` können leer sein. Ein Client sollte den entsprechenden Abschnitt ausblenden, statt ein leeres Array anzuzeigen. Das Protokoll liefert nicht die Kernzahl des Servers: eine CPU-Anzeige kann daher kein echter Prozentwert sein, der Wert muss als Last dargestellt werden.
{{% /notice %}}

## Konfigurationen und Modul-Lebenszyklus

Eine **Konfiguration** ist eine benannte Menge von Modulen (Bibliothek, Label, Profil), die der Server auf einmal neu laden kann. Die Liste steht in `controllerdata.availableconfs`, die aktive Konfiguration in `controllerdata.currentconf`.

| Aktion | Befehl | Detail |
|---|---|---|
| Konfiguration laden | [`CL`]({{% relref "client-messages.de.md" %}}#cl) | Lädt alle Module der Konfiguration |
| Aktuelle Konfiguration speichern | [`CS`]({{% relref "client-messages.de.md" %}}#cs) | Unter dem angegebenen Namen |
| Gespeicherte Konfiguration löschen | [`CD`]({{% relref "client-messages.de.md" %}}#cd) | Nach Name - rührt nicht an, was gerade geladen ist |
| Leere gespeicherte Konfiguration erstellen | [`CE`]({{% relref "client-messages.de.md" %}}#ce) | Erforderliches Setup - ohne Module, anders als `CS` |
| Modul einer gespeicherten Konfiguration hinzufügen/aktualisieren | [`CA`]({{% relref "client-messages.de.md" %}}#ca) | Ändert direkt den gespeicherten Datensatz, nicht die laufende Sitzung |
| Modul einer gespeicherten Konfiguration entfernen | [`CK`]({{% relref "client-messages.de.md" %}}#ck) | Nach Label - ebenso, ändert direkt den gespeicherten Datensatz |
| Setup einer gespeicherten Konfiguration aktualisieren | [`CU`]({{% relref "client-messages.de.md" %}}#cu) | Nur Ausrüstung/Optik, nicht die Modulliste |
| Modul laden | [`ML`]({{% relref "client-messages.de.md" %}}#ml) | Bibliothek, Label, optionales Profil |
| Modul entladen | [`MK`]({{% relref "client-messages.de.md" %}}#mk) | Nach Modulname |

Die tatsächlich geladenen Module sind die des Dumps (`d.m`); sie erscheinen und verschwinden über [`aa`]({{% relref "server-messages.de.md" %}}#aa) und [`dm`]({{% relref "server-messages.de.md" %}}#dm). Die Konfiguration enthält **niemals** `GlobalDatastore` (siehe unten), das immer vorhanden ist.

{{% notice style="note" title="Eine Konfiguration startet ihre Ausrüstung, keine eingefrorene Treiberliste" %}}
`CL` startet die INDI-Treiber, die die Ausrüstung der Konfiguration benötigt, genauso wie es [`YE`]({{% relref "client-messages.de.md" %}}#indi) täte — siehe [Konfigurations-Setups](#configuration-setups). Es gibt keine eingefrorene Treiber-Momentaufnahme mehr, die mit der Modulliste synchron gehalten werden müsste.
{{% /notice %}}

{{% notice style="note" title="Eine gespeicherte Konfiguration löschen" %}}
[`CD`]({{% relref "client-messages.de.md" %}}#cd) entfernt eine gespeicherte Konfiguration (und ihr eventuelles Setup) aus der Datenbank — ohne das gerade Geladene/Laufende anzurühren, nur der gespeicherte Datensatz verschwindet. Eine Konfiguration, die ein Client nicht mehr will, bliebe sonst dauerhaft in `controllerdata.availableconfs` (vor `CD` konnte sie nur unter demselben Namen durch ein weiteres `CS` überschrieben werden).
{{% /notice %}}

{{% notice style="note" title="Eine gespeicherte Konfiguration bearbeiten, ohne sie zu laden" %}}
[`CE`]({{% relref "client-messages.de.md" %}}#ce), [`CA`]({{% relref "client-messages.de.md" %}}#ca), [`CK`]({{% relref "client-messages.de.md" %}}#ck) und [`CU`]({{% relref "client-messages.de.md" %}}#cu) bauen oder bearbeiten die Modulliste oder das Setup einer gespeicherten Konfiguration direkt in der Datenbank, unabhängig von `controllerdata.currentconf` und davon, welche Module gerade geladen sind. `CS`/`CL` bleiben die einzigen Befehle, die die laufende Sitzung anrühren - diese vier starten, beenden oder konfigurieren nie ein laufendes Modul, sie ändern nur, was `CL` später laden würde.
{{% /notice %}}

### Konfigurations-Setups (`configurationsetups`) {#configuration-setups}

Eine Konfiguration kann ein Setup haben: die Ausrüstung (eine Zeile des GlobalDatastore-Grids `equipments`), die Hauptoptik und die Leitoptik (Zeilen des Grids `optics`), mit denen sie genutzt wird, jeweils nach Name. Der Server speichert es in der Tabelle `CONFIGURATIONSETUPS`, mit dem Konfigurationsnamen als Schlüssel. Eine Ausrüstung enthält keine Optik, denn dieselbe Ausrüstung wird mit mehreren Tuben genutzt: Die Zuordnung gehört zur Konfiguration.

`CS` speichert das Setup, wenn sein optionales Feld `setup` ein nicht leeres `equipment` hat; ohne dieses Feld bleibt das gespeicherte Setup dieses Namens erhalten. [`CU`]({{% relref "client-messages.de.md" %}}#cu) aktualisiert es allein, ohne die Modulliste der laufenden Sitzung zu speichern. `CD` löscht es. Früher gespeicherte Konfigurationen haben kein Setup.

```json
"configurationsetups": {
  "Sim": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" }
}
```

`CL` liest das Setup der Konfiguration und startet ihre Ausrüstung genauso, wie es [`YE`]({{% relref "client-messages.de.md" %}}#indi) täte (siehe [Ausrüstung](#equipment-rigs)) — eine Konfiguration ohne festgelegte Ausrüstung startet keinen Treiber, und der Server protokolliert stattdessen eine Warnung. Das Setup ändert nicht die Optik der geladenen Module: Dieser Teil bleibt rein beschreibend, für den Einrichtungsassistenten des Web-Clients und das Konfigurations-Panel.

### INDI-Server und Treiber {#indi-server-and-drivers}

Außer wenn `controllerdata.indiserver` den Wert `"N"` hat, steuert der Server eine eingebettete INDI-Instanz. Die Befehle [`YA`/`YZ`/`YL`/`YR`/`YS`]({{% relref "client-messages.de.md" %}}#indi) starten und stoppen sie und verwalten die Treiber; `controllerdata.indidrivers` liefert den verfügbaren Katalog und `controllerdata.indiactivedrivers` das, was läuft. `binary` ist der Wert, der als `driver` in `YL`, `YR` und `YS` übergeben wird. `controllerdata.indidriverstatus` zeigt, ob jeder Treiberprozess tatsächlich läuft.

`controllerdata.indidrivers` ist der Katalog, gelesen aus den INDI-XML-Dateien. Ein Element pro Treiber:

| Feld (`indidrivers[]`) | Bedeutung |
|---|---|
| `label` | Katalogname des Treibers, zur Anzeige |
| `binary` | Treiber-Executable, der Wert, der als `driver` in `YL`, `YR` und `YS` übergeben wird |
| `family` | INDI-Gerätegruppe (`CCDs`, `Telescopes`, `Focusers`, `Filter Wheels`...); dient dazu, Treiber nach Gerätetyp zu gruppieren |
| `mdpd` | `true`, wenn ein Prozess dieses Binarys mehrere Geräte registrieren kann („multiple devices per driver“) |
| `manufacturer` | Attribut `manufacturer` des Treibers in der XML-Datei, `""` wenn nicht vorhanden |
| `version` | In der XML-Datei deklarierte Treiberversion, `""` wenn nicht vorhanden |
| `installed` | `true`, wenn das Binary im `PATH` oder im Verzeichnis von `indiserver` gefunden wird. Ein Element mit `false` ist im XML deklariert, kann aber nicht gestartet werden |

`controllerdata.indiactivedrivers` hat ein Element pro vorhandenem Gerät auf dem INDI-Bus:

| Feld (`indiactivedrivers[]`) | Bedeutung |
|---|---|
| `name` | Tatsächlicher Gerätename auf dem Bus; entspricht `label`, bis sich das Gerät registriert. Ein mdpd-Binary kann mehrere Geräte registrieren, daher können `name` und `label` abweichen |
| `label` | Katalogname des gestarteten Treibers |
| `binary` | Treiber-Executable. Für ein Gerät, das OST nicht gestartet hat, aus `driverExec` gefüllt, sobald bekannt |
| `family` | INDI-Gerätegruppe, aus dem Katalogeintrag von `binary` |
| `onBus` | `true`, sobald das Gerät am Bus registriert ist. `false` für den Eintrag, der beim Start eines Treibers durch OST veröffentlicht wird: Sein `name` ist dann das Katalog-Label, oft nicht der echte Gerätename. Wählen oder speichern Sie keinen Gerätenamen aus einem Eintrag mit `onBus: false` |
| `connection` | `connected`, `connecting`, `disconnected`, `error` oder `unknown`, siehe nächste Tabelle |
| `interfaces` | Vom Treiber gemeldete Gerätetypen. Dekodiert aus der Bitmaske `DRIVER_INFO.DRIVER_INTERFACE` mit einer festen Namenstabelle, in Bitreihenfolge: `telescope`, `ccd`, `guider`, `focuser`, `filter`, `dome`, `gps`, `weather`, `ao`, `dustcap`, `lightbox`, `detector`, `rotator`, `spectrograph`, `correlator`, `aux`, `output`, `input`, `power`, `imu`, `pac`. Unbekannte Bits werden ignoriert. `[]` solange unbekannt |
| `driverExec` | Executable, dem das Gerät gehört (`DRIVER_INFO.DRIVER_EXEC`), `""` solange unbekannt |
| `driverVersion` | Vom Gerät gemeldete Treiberversion (`DRIVER_INFO.DRIVER_VERSION`), `""` solange unbekannt |
| `message` | Letzte vom Gerät gesendete Nachricht, ohne umgebende Leerzeichen, höchstens etwa 200 Zeichen, `""` wenn keine |
| `messageTime` | Zeitpunkt von `message`, ISO 8601 UTC, `""` wenn keine |

`connection` stammt aus der Switch-Property `CONNECTION` des Geräts:

| `connection` | Property `CONNECTION` |
|---|---|
| `connected` | `CONNECT` ist On, Zustand Ok oder Idle |
| `connecting` | Zustand Busy |
| `error` | Zustand Alert |
| `disconnected` | `CONNECT` ist Off |
| `unknown` | Property noch nicht empfangen |

Ein älterer Server sendet die neuen Felder nicht. Ein Client muss Elemente ohne diese Felder akzeptieren und sie als unbekannt behandeln.

{{% notice style="warning" title="YA/YZ/YL/YR/YS haben keine eigene Bestätigung" %}}
Keiner dieser Befehle sendet eine eigene Bestätigungsnachricht. Für Treiber [`indidriverstatus`](#indi-driver-status) lesen: Nach `YL`/`YR` geht der Treiber auf `starting`, dann auf `running`, wenn sich sein Gerät registriert, auf `nodevice`, wenn der Prozess läuft, aber keine Hardware findet, oder auf `exited`, wenn der Prozess endet. Nach `YS` verlässt das Element die Liste, sobald der Prozess und seine Geräte weg sind. `indiactivedrivers[].connection` zeigt dann, ob jedes Gerät verbunden ist. `YA`/`YZ` erzeugen kein eigenes `uc`, nur `l`-Nachrichten (Log) für einen Menschen; stattdessen `controllerdata.indiserver` lesen, das den Auf/Ab-Zustand des eingebetteten Servers live verfolgt (auch nach einem Absturz).
{{% /notice %}}

### Treiberstatus (`indidriverstatus`) {#indi-driver-status}

`controllerdata.indidriverstatus` zeigt für jedes Treiber-Binary, ob der Treiberprozess läuft und seine Hardware gefunden hat. Der Server baut es aus drei Quellen: den lokalen OS-Prozessen (derselbe Scan wie `indiosprocesses`), den Treibern, deren Start OST angefordert wurde, und den vorhandenen Geräten aus `indiactivedrivers`. Ein Binary wird gelistet, wenn mindestens eines davon zutrifft: Ein lokaler Prozess führt es aus, OST hat es gestartet (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`, siehe `requested`) und seitdem nicht gestoppt (`YS`, `YF`, `YZ`), oder ein vorhandenes Gerät gehört dazu.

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

| Feld (`indidriverstatus[]`) | Bedeutung |
|---|---|
| `binary` | Treiber-Executable, der Wert, der als `driver` in `YL`, `YR` und `YS` übergeben wird |
| `label` | Erstes Katalog-Label für dieses Binary, sonst der erste Gerätename, sonst `binary` |
| `family` | Erste Katalogfamilie für dieses Binary, `""` wenn nicht im Katalog |
| `state` | Zustand des Treibers, siehe nächste Tabelle |
| `pids` | PIDs der lokalen OS-Prozesse, die dieses Binary ausführen; `[]` wenn keine |
| `devices` | Namen aller `indiactivedrivers`-Einträge dieses Binarys (`indiactivedrivers[].name`), ob schon am Bus oder noch nicht. Kann in jedem Zustand nicht leer sein, zum Beispiel `starting`, `nodevice` oder `duplicate` |
| `requested` | `true`, wenn OST den Start dieses Treibers angefordert bekam (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`) und seitdem kein `YS`/`YF`/`YZ` erhalten hat. Ein `YL` auf einen schon laufenden Treiber setzt es ebenfalls |
| `startedAt` | Zeitpunkt der Startanforderung, ISO 8601 UTC, `""` wenn nicht `requested`. Ein `YL` auf einen schon laufenden Treiber behält den bisherigen Wert |

Die erste zutreffende Regel bestimmt den Zustand:

| `state` | Regel | Bedeutung |
|---|---|---|
| `duplicate` | Mehr als ein lokaler Prozess führt dieses Binary aus | Doppelte Prozesse; die überzähligen mit `YT` beenden |
| `running` | Mindestens eines seiner Geräte ist am Bus registriert | Der Treiber läuft und stellt sein(e) Gerät(e) bereit |
| `starting` | Vor weniger als 30 s angefordert, seit dieser Anforderung nicht `running`, kein Gerät am Bus | Warten |
| `nodevice` | Ein lokaler Prozess läuft, kein Gerät am Bus | Der Treiber läuft, hat aber keine Hardware gefunden (nicht angeschlossen, falscher Port, Rechte) |
| `exited` | Angefordert, kein Prozess, kein Gerät am Bus | Der Treiber hat ohne `YS` beendet (Absturz, fehlende Bibliothek, Hardwarefehler) |
| `nodevice` | Jeder andere Fall: nicht angefordert, kein Prozess, ein Gerät in `indiactivedrivers`, aber nicht am Bus | Gerät bekannt, aber nicht am Bus |

Ein Gerät in `indiactivedrivers`, das noch nicht am Bus registriert ist, zählt nicht für `running`. Hat ein angeforderter Treiber einmal `running` erreicht, geht er nie zurück auf `starting`, auch nicht innerhalb seines 30-s-Fensters: Verlassen seine Geräte den Bus, geht er auf `nodevice` oder `exited`. Das wird durch `YS`, `YR`, `YZ` oder einen Start, der wirklich einen neuen Prozess startet, zurückgesetzt. Wenn ein angeforderter Treiber endet, werden seine Geräte aus `indiactivedrivers` entfernt, daher ist `devices` bei einem `exited`-Eintrag `[]`.

Die Liste ist nach `family`, dann nach `label` sortiert. Der Server berechnet sie neu bei jedem `systemwatcher`-Tick, wenn sich ein Gerät am Bus registriert oder ihn verlässt, wenn sich die Geräteliste von `indiactivedrivers` ändert (eine reine Aktualisierung von `connection`, `interfaces`, `driverExec`, `driverVersion` oder `message` löst es nicht aus), alle 2 s, solange mindestens ein Treiber `requested` ist, wenn ein Treiber gestartet, gestoppt oder neu geladen wird, wenn die Verbindung zum INDI-Bus verloren geht und wenn der INDI-Server gestoppt wird. Er sendet ein `uc` nur, wenn die Liste von der zuletzt gesendeten abweicht.

Wenn ein angeforderter Treiber auf `exited` geht, schreibt der Server einmal eine Warnung ins Log. Ein Client behandelt diesen Zustand mit den vorhandenen Befehlen, ein neuer Befehl ist nicht nötig:

- `YL` mit diesem `binary` startet den Treiber neu;
- `YS` mit diesem `binary` verwirft das Element: Es setzt `requested` zurück, und da weder Prozess noch Gerät übrig sind, verlässt das Element die Liste.

Das Stoppen des INDI-Servers (`YZ`) setzt alle `requested`-Flags zurück. Der Verlust der Verbindung zum INDI-Bus ändert sie nicht.

Ein älterer Server sendet diesen Schlüssel nicht. Ein Client kann dann aus `indiactivedrivers` ein `running`-Element pro `binary` bilden.

### Ausrüstungen (`activeequipment`) {#equipment-rigs}

Eine Ausrüstung ist eine Gruppe von Zeilen des GlobalDatastore-Grids `equipments` mit demselben `name`: eine Zeile pro Gerät, jede mit einem `device` (ein INDI-Gerätename, oder ein Treiberprogramm, wenn `role` den Wert `driver` hat) und einer `role` (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, oder `driver` für ein zusätzliches, an kein Gerät gebundenes Treiberprogramm). Zwei Zeilen können dieselbe Rolle teilen - z. B. zwei Kameras an derselben Ausrüstung, je an einem eigenen Tubus. Eine Ausrüstung enthält keine Optik: Eine Konfiguration ordnet einer Ausrüstung ihre Optiken zu (siehe [Konfigurations-Setups](#configuration-setups)).

[`YE`]({{% relref "client-messages.de.md" %}}#indi) startet eine Ausrüstung über ihren Namen. Der Server:

1. ermittelt das Treiberprogramm jeder Zeile: bei einer `driver`-Zeile ist ihr `device`-Wert bereits das Programm; bei jeder anderen Zeile das Programm des laufenden Geräts, sein `DRIVER_EXEC`, das Programm, das dieses Gerät zuletzt im laufenden Zustand nutzte (der Server speichert Gerätename → Programm aus `DRIVER_EXEC` in seiner Datenbank), den Katalogeintrag, dessen Label zum Gerätenamen passt (gleiche Regel wie bei mdpd-Treibern), dann das einzige Katalogprogramm des Gerätetyps der Rolle, dessen Hersteller den Gerätenamen beginnt (z. B. „ToupTek ATR2600C“ → `indi_toupcam_ccd`, Katalog-Label „Toupcam“);
2. startet den eingebetteten INDI-Server, falls er nicht läuft (nicht, wenn `indiserver` `"N"` ist);
3. startet die Treiber. Solange ein mdpd-Treiber sein Gerät noch nicht registriert hat, warten die nächsten mdpd-Treiber; die anderen Treiber starten sofort;
4. verbindet jedes Gerät der Ausrüstung, sobald es sich registriert, und verbindet die bereits am Bus vorhandenen, nicht verbundenen Geräte.

Es ist immer nur eine Ausrüstung gestartet. Bei jedem `YE` werden die Treiber der gestarteten Ausrüstung freigegeben, die die neue Liste nicht braucht, auch wenn dieselbe Ausrüstung nach einer Änderung ihrer Zeile erneut gestartet wird. [`YF`]({{% relref "client-messages.de.md" %}}#indi) gibt die Treiber einer Ausrüstung frei; bei einer Ausrüstung, die nicht die gestartete ist, bleiben die Treiber der gestarteten Ausrüstung erhalten. Freigeben stoppt einen Treiber oder trennt seine Geräte, wenn `indiserver` `"N"` ist. `YZ` löscht ebenfalls die gestartete Ausrüstung.

Ein Gerätename ohne gefundenen Treiber (das Gerät ist nicht am Bus und sein Name passt zu keinem Katalog-Label, was bei manchen mdpd-Treibern vorkommt) steht in `unresolved` und wird als Warnung protokolliert. Tragen Sie sein Treiberprogramm als eigene Zeile mit Rolle `driver` ein, um das zu beheben.

```json
"activeequipment": {
  "name": "Sim rig",
  "drivers": ["indi_simulator_ccd", "indi_simulator_telescope"],
  "devices": ["CCD Simulator", "Telescope Simulator"],
  "unresolved": [],
  "startedAt": "2026-12-10T12:00:00Z"
}
```

| Feld (`activeequipment`) | Bedeutung |
|---|---|
| `name` | Name der gestarteten Ausrüstung, `""` wenn keine gestartet ist |
| `drivers` | Für die Ausrüstung gestartete Treiberprogramme |
| `devices` | Gerätenamen der Ausrüstung (jeder Name einmal) |
| `unresolved` | Gerätenamen ohne gefundenen Treiber |
| `startedAt` | Zeitpunkt des `YE`, ISO 8601 UTC, `""` wenn keine Ausrüstung gestartet ist |

`YE` und `YF` senden keine eigene Bestätigung: Lesen Sie `activeequipment` für die Ausrüstung, `indidriverstatus` für die Treiber und `indiactivedrivers[].connection` für die Geräte. `CL` und `YX` nutzen dieselbe Startwarteschlange: Nur mdpd-Treiber warten aufeinander, die anderen starten sofort. Der Einrichtungsassistent fügt eine `driver`-Zeile für die Treiber der darin gewählten Geräte hinzu (Rotatoren, Abdeckungen und anderes Zubehör eingeschlossen), damit `YE` sie startet, auch bevor ihre Geräte auf dem Bus sind.

{{% notice style="warning" title="Grid-Änderungen bleiben nur nach dem Speichern des Profils erhalten" %}}
Die Grids `equipments`, `optics` und `locations` gehören zum Profil von GlobalDatastore. `GC`, `GU` und `GD` ändern nur den Speicher des Servers. Senden Sie `PS` an GlobalDatastore (Profil `default`), damit die Änderung einen Neustart übersteht. Das Ausrüstungs-Panel und der Einrichtungsassistent des Web-Clients senden es nach ihren eigenen Änderungen.
{{% /notice %}}

### Automatische Hardware-Erkennung {#hardware-auto-detect}

Zwei sich ergänzende Mechanismen, die beide denselben Treiber-Startweg wie `YL` nutzen, erlauben es einem Client, INDI-Treiber für angeschlossene Hardware zu starten, ohne dass der Nutzer sie einzeln aus dem Katalog auswählen muss.

**Stufe 1 — bekannte USB-Hardware.** [`YX`]({{% relref "client-messages.de.md" %}}#indi) untersucht die aktuell angeschlossenen USB-Geräte und gleicht die Vendor-/Product-ID jedes Geräts mit den auf dem Rechner bereits installierten udev-Regeldateien ab (das eigene SDK-Paket des Herstellers oder die Pakete von indi-3rdparty/INDIGO) — keine vom Server selbst gepflegte Liste, sodass ein neues Kameramodell oder eine neue Zubehör-ID erkannt wird, sobald dieses Paket aktualisiert wird, ohne dass der Server selbst aktualisiert werden muss. Eine Handvoll Hersteller ohne brauchbare produktspezifische Regel (deren eigene udev-Regel vergibt Berechtigungen nur auf Herstellerebene) fällt stattdessen auf einen fest hinterlegten Standardtreiber zurück. Einen Kandidaten zu starten, dessen Hardware tatsächlich nicht vorhanden ist, ist unschädlich — es registriert sich nichts, und einen bereits laufenden Treiber erneut zu starten ist wirkungslos.

**Stufe 2 — USB-Seriell-Geräte.** Die Vendor-/Product-ID eines generischen USB-Seriell-Adapters sagt nichts darüber aus, was tatsächlich daran angeschlossen ist; dieser Teil ist daher ein einmal pro Gerät durchgeführtes manuelles Pairing: `controllerdata.serialdevices` (gefüllt durch [`YQ`]({{% relref "client-messages.de.md" %}}#indi), ohne Payload) listet jedes aktuell angeschlossene `/dev/ttyUSB*`/`/dev/ttyACM*` auf, mit einem bereits ausgefüllten Feld `knownBinary` für alles, was schon einmal gepairt wurde. Für einen noch nicht gepairten Eintrag fragt ein Client den Nutzer, um welchen Treiber es sich handelt, und sendet [`YW`]({{% relref "client-messages.de.md" %}}#indi) mit `pairingKey` und `devnode` dieses Eintrags; der Server startet den Treiber sofort und merkt sich das Pairing, indiziert über die eigene USB-Seriennummer des Adapters, falls eine programmiert ist, sonst über seinen physischen Portpfad — in beiden Fällen nicht `/dev/ttyUSBx` selbst, das über Neustarts hinweg nicht garantiert stabil bleibt. Ein gepairtes Gerät wird danach bei jedem späteren `YX` automatisch aufgelöst, genau wie Hardware aus Stufe 1. [`YV`]({{% relref "client-messages.de.md" %}}#indi) macht ein Pairing allein anhand von `key` rückgängig, genauso wie [`CD`]({{% relref "client-messages.de.md" %}}#cd) eine gespeicherte Konfiguration entfernt: nur der Eintrag verschwindet, ein für dieses Gerät bereits gestarteter Treiber läuft weiter.

| Feld (`serialdevices[]`) | Bedeutung |
|---|---|
| `devnode` | Der Gerätepfad (`/dev/ttyUSBx`, `/dev/ttyACMx`) |
| `pairingKey` | Stabiler Bezeichner, als `key` an `YW` zurückzusenden |
| `vendorId` / `productId` | Die eigenen USB-IDs des Adapter-Chips — identifizieren den Adapter, nicht das, was daran angeschlossen ist |
| `manufacturer` / `product` | Die eigenen USB-Strings des Adapters, zur Anzeige |
| `knownBinary` | Der Treiber, mit dem dieses Gerät bereits gepairt wurde, leer falls noch keiner |

{{% notice style="tip" title="YW setzt auch den Port des Geräts, bevor es sich verbindet" %}}
Sobald der über `YW` gestartete Treiber sein Gerät auf dem Bus registriert, setzt der Server dessen INDI-Eigenschaft `DEVICE_PORT` auf den gepaarten Port, bevor eine automatische Verbindung stattfindet — hier ist nichts für einen Client zu tun, das geschieht vollständig serverseitig.
{{% /notice %}}

### Diagnose-Taskmanager (`indiosprocesses` / `YT`)

`controllerdata.systemwatcher.indiosprocesses` (siehe [`systemwatcher`](#systemwatcher-server-load) oben) ist ein roher OS-Level-Bestand jedes tatsächlich laufenden `indiserver`-/`indi_*`-Prozesses, aktualisiert bei jedem `systemwatcher`-Tick, unabhängig von `controllerdata.indiserver`. Es ergänzt `indiactivedrivers`, ersetzt es aber nicht: `indiactivedrivers` ist Bus-Ebene, ein Element pro eindeutigem Geräte-**Namen**, kann also zwei doppelte OS-Prozesse, die dasselbe Gerät zeigen, nicht unterscheiden — `indiosprocesses` kann das, da es rohe `pid`/`ppid`/`binary`-Tripel listet.

[`YT`]({{% relref "client-messages.de.md" %}}#indi) beendet einen dieser Prozesse per PID. Es ist absichtlich unabhängig vom Wert von `controllerdata.indiserver` verfügbar, egal ob der beendete Prozess der ist, den der Server selbst gestartet oder übernommen hat — siehe die Warnung zu `YT` in Client → Server-Nachrichten zur serverseitigen PID-Überprüfung. Ein Beenden braucht keine explizite Resynchronisierung: Wenn ein Treiberprozess stirbt, meldet `indiserver` seine Geräte als verschwunden, und `indiactivedrivers` und `indidriverstatus` werden daraus aktualisiert. Wenn der beendete Prozess der vom Server selbst verfolgte `indiserver` war, springt `controllerdata.indiserver` sofort auf `"D"`.

## Das Modul `GlobalDatastore` {#globaldatastore}

`GlobalDatastore` ist im Dump ein Modul **wie jedes andere** (`d.m.GlobalDatastore`, mit Properties, Elementen, Grids, Profilen), spielt aber eine zentrale Rolle:

- es wird vom Server **vor allen anderen Modulen** erstellt und ist **immer vorhanden**: `MK` darauf wird abgelehnt, und es ist nie Teil einer Konfiguration;
- es trägt das **gemeinsame Ausrüstungsverzeichnis**, das alle anderen Module nutzen: Optiken, Standorte, Ausrüstungen (Gerätesätze) und INDI-Server.

Seine Grids dienen als Quelle für Auswahllisten (LOV) gleichen Namens, die in `d.lovs` stehen (`optics`, `locations`, `equipments`, `servers`) und bei jeder Änderung des Grids neu aufgebaut werden - `equipments` aus dem `name` jeder Zeile, sie listet also Ausrüstungsnamen auf, auch wenn mehrere Zeilen sich jetzt einen teilen. Eine statische LOV `equipmentroles`, an kein Grid gebunden, listet die Rollenwerte (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, `driver`). Die anderen Module nutzen sie so: Die Wahl einer Optik füllt Brennweite und Durchmesser, die Wahl eines Standorts füllt Breite, Länge und Höhe, die Wahl eines Ausrüstungssatzes löst die Geräte der Ausrüstung nach Rolle auf (siehe [Ausrüstungen](#equipment-rigs)).

Bereitgestellte Properties:

| Property | Rolle |
|---|---|
| `devices` | Ausgewählter Ausrüstungssatz und GPS (`equipments`, `gps`) |
| `devicesactions` | Schaltflächen: Geräte verbinden/trennen, Konfigurationen laden (`condevs`, `discondevs`, `loadconfs`) |
| `server` | Host und Port des INDI-Servers (`host`, `port`) |
| `serveractions` | Schaltflächen: INDI-Server verbinden/trennen (`conserv`, `disconserv`) |
| `startup` | Kontrollkästchen für den automatischen Start (`indiatstart`, `devatstart`, `confsatstart`) |
| `equipments` | Grid der Ausrüstungssätze |
| `locations` | Grid der Standorte (Icons `refresh` = GPS lesen, `add` = aktuelle Zeile hinzufügen) |
| `optics` | Grid der Optiken |
| `servers` | Grid der INDI-Server |

Alle Properties werden mit den Standardnachrichten bedient (`SV`, `SA`, `GC` …, `I3`/`I4` auf `locations`); ein generischer Client zeigt sie wie jedes andere Modul an. Rooster stellt sie in einem eigenen Tab seiner Einstellungsseite dar, wobei es die Properties mit Profil (`hasprofile`) auswählt und nach `level1`/`level2` gruppiert.

## Dateisystem {#fichiers}

Der Server veröffentlicht die Liste der erzeugten Dateien (Bilder, Sequenzen, Archive) im Ordner `--webroot`, ohne dass der Client danach fragen muss. Dieser Mechanismus ist unabhängig von den Modulen.

### Im Dump: `d.files`

```json
"files": {
  "folders": ["", "/Allsky", "/Sequencer/gam Cyg/LIGHT/Luminance"],
  "files": ["/image1.jpeg", "/rapport.txt"],
  "selectedfolder": "/home/gilles/ostmedia"
}
```

| Feld | Inhalt |
|---|---|
| `folders` | **Alle** Unterordner des Webroots, rekursiv, Pfade relativ zum Webroot und mit führendem `/`. Das Wurzelverzeichnis ist die leere Zeichenkette `""`. Nicht sortiert. |
| `files` | Die Dateien **nur des ausgewählten Ordners** (nicht rekursiv), Pfade relativ zum Webroot und mit führendem `/`. Alle Dateien, ohne Erweiterungsfilter. |
| `selectedfolder` | Der ausgewählte Ordner als **absoluter Pfad im Dateisystem des Servers** (nicht relativ). |

Es gibt weder Paginierung noch Größenbegrenzung: bei einem sehr gefüllten Webroot kann die Liste lang sein.

### Den Ordner wählen: `FS`

[`FS`]({{% relref "client-messages.de.md" %}}#fs) bestimmt den Ordner, der überwacht und dessen Dateien aufgelistet werden sollen. Der Server überwacht den **Inhalt** immer nur eines **einzigen** Ordners; der Ordnerbaum (`folders`) wird unabhängig davon verfolgt, siehe unten.

{{% notice style="warning" title="Der ausgewählte Ordner gilt global für den Server" %}}
Es gibt keinen Ordner pro Client: ein `FS` ändert die Dateiliste, die **alle** verbundenen Clients sehen. Ein Client sollte es nicht für eine rein „lokale“ Navigation verwenden, wenn andere Clients verbunden sein können.

Der Pfad **wird validiert**: das Ziel muss existieren und innerhalb des Webroots liegen (kein Entkommen über `../`). Eine ungültige Anfrage wird serverseitig abgelehnt (protokolliert, kein Zustandswechsel) — sie liefert nicht stillschweigend eine leere Liste.
{{% /notice %}}

Ein erfolgreiches `FS` ersetzt die Dateiliste vollständig: der Client erhält eine einzige [`uc`]({{% relref "server-messages.de.md" %}}#uc)-Nachricht `files` mit der kompletten neuen Liste, keinen Strom von `af`/`df` — eine Ordnerauswahl ist keine Änderung am Dateisystem, es wurde tatsächlich nichts hinzugefügt oder entfernt. Es gibt **keine** Nachricht, die den neuen `selectedfolder` selbst ankündigt, der nur im Dump existiert.

### Ordnerbaum vs. Dateien des ausgewählten Ordners

`folders` (der gesamte rekursive Baum) und `files` (der Inhalt des ausgewählten Ordners) haben unterschiedliche Reichweiten:

| | Reichweite | Live-Aktualisierungen |
|---|---|---|
| `folders` / `ad` / `dd` | **Der gesamte Webroot**, rekursiv — unabhängig von der aktuellen Auswahl | Immer, unabhängig von der aktuellen `FS`-Auswahl |
| `files` / `af` / `df` | **Nur der ausgewählte Ordner** | Nur für Änderungen am Ordner, den das letzte `FS` ausgewählt hat |

Ein Ordner, der irgendwo im Webroot erstellt oder gelöscht wird, wird live über `ad`/`dd` gemeldet, auch wenn kein Client ihn gerade ausgewählt hat. Eine Datei wird nur über `af`/`df` gemeldet, wenn sie den Ordner betrifft, den das `FS` eines Clients zuletzt ausgewählt hat — `files`/`af`/`df` sagen nichts über den Inhalt anderer Ordner aus, ein Client muss dorthin ein `FS` senden, um es zu erfahren.

### Aktualisierungen: `af` / `df` / `ad` / `dd`

Wenn sich der Ordnerbaum oder der Inhalt des ausgewählten Ordners tatsächlich ändert, sendet der Server eine Nachricht pro betroffenem Pfad — der Wert ist der reine Pfad selbst, nicht in ein Objekt oder Array verpackt:

```json
{ "af": "/Sequencer/gam Cyg/LIGHT/Luminance/img_001.FITS" }
{ "df": "/rapport.txt" }
{ "ad": "/Sequencer/neues Ziel" }
```

| Schlüssel | Bedeutung |
|---|---|
| `af` | Datei im ausgewählten Ordner hinzugekommen |
| `df` | Datei aus dem ausgewählten Ordner verschwunden |
| `ad` | Unterordner irgendwo im Webroot erschienen |
| `dd` | Unterordner irgendwo im Webroot verschwunden |

Jede Nachricht trägt genau einen Pfad (N Dateien = N Nachrichten) — siehe [`af`/`df`/`ad`/`dd`]({{% relref "server-messages.de.md" %}}#af) für die vollständige Referenz. Eine Umbenennung wird als Löschung gefolgt von einer Erstellung gemeldet: der Server vergleicht eine Vorher-/Nachher-Liste, er erkennt Umbenennungen nicht als solche.

Nach den Pfad-Nachrichten sendet der Server [`uc`]({{% relref "server-messages.de.md" %}}#uc)-Nachrichten `files` und/oder `folders` mit der vollständigen aktualisierten Liste — aber nur für das, was sich bei diesem Durchlauf tatsächlich geändert hat, nie bedingungslos. Ein Client kann also entweder die Pfad-Ereignisse laufend anwenden oder seine Liste(n) einfach mit der/den passenden `uc`-Nachricht(en) ersetzen.

### Die URL einer Datei bilden {#building-a-file-url}

Die Pfade in `files` sind relativ zum Webroot und beginnen mit `/`. Die URL einer Datei ist die Basis-URL der Medien des Servers (`http(s)://hostname/ostmedia/`, siehe den Hinweis „URLs media“ im [Datenmodell]({{% relref "structure.de.md" %}})) gefolgt vom Pfad. Vorsicht beim führenden `/`: an eine Basis angehängt, die schon mit `/` endet, ergibt es ein doppeltes `//`.

### Was das Ereignis nicht leistet

Der Server erkennt das **Hinzufügen, Löschen und Umbenennen** von Dateien, nicht die Änderung des Inhalts einer bestehenden Datei: ein unter demselben Namen neu geschriebenes Bild löst kein Ereignis aus. Das gilt für die Vorschaubilder der Module, deren URL bei jeder Aufnahme identisch bleibt: ein Client muss einen Cache-Busting-Parameter (`?t=` + Zeitstempel) anhängen, wenn er ein Bild nach einer Aktualisierung seiner Property neu lädt.

## Dateiexport {#file-export}

Eine serverweite Auswahl von Webroot-Pfaden (Dateien und/oder Ordner, gleiche Konvention wie `folders`/`files` oben), die gezippt und heruntergeladen werden kann - unabhängig von der Ordner-/Dateinavigation oben und von jedem Modul.

| Befehl | Wirkung |
|---|---|
| [`FA`]({{% relref "client-messages.de.md" %}}#fa) | Einen Pfad der Auswahl hinzufügen/entfernen |
| [`FC`]({{% relref "client-messages.de.md" %}}#fc) | Auswahl leeren |
| [`FZ`]({{% relref "client-messages.de.md" %}}#fz) | Schnappschuss der Auswahl erstellen und neuen Zip-Auftrag starten |

`controllerdata.selecteditems` (eine einfache Liste von Pfaden) verfolgt die aktuelle Auswahl, aktualisiert bei jedem `FA`/`FC`. Sie bleibt von `FZ` unverändert, sodass sofort ein zweiter, unabhängiger Auftrag aus derselben oder einer angepassten Auswahl gestartet werden kann.

`controllerdata.zipjobs` ist die Liste der Export-Aufträge, laufend und abgeschlossen:

```json
"zipjobs": [
  { "id": "3", "state": "running", "link": "", "createdat": 1731600000000 },
  { "id": "2", "state": "done", "link": "/exports/export-2.zip", "createdat": 1731599000000 }
]
```

| Feld | Inhalt |
|---|---|
| `id` | Auftragskennung, eindeutig für die Lebensdauer des Servers |
| `state` | `running`, `done` oder `error` |
| `link` | Webroot-relativer Pfad des fertigen Archivs, siehe [Die URL einer Datei bilden](#building-a-file-url) - leer bis `done` |
| `createdat` | Epoch-Millisekunden, wann der Auftrag gestartet wurde |

{{% notice style="tip" title="Keine eigene Nachricht für den Abschluss eines Auftrags" %}}
Wie bei `YA`/`YZ` für den eingebetteten INDI-Server gibt es keine Bestätigung des Abschlusses eines Auftrags über die `uc`-Aktualisierung von `zipjobs` hinaus, die zufällig dessen neuen `state` mitträgt - ein Client, der einen Auftrag beobachtet, muss `zipjobs` bei jeder Änderung als Ganzes erneut prüfen, nicht nur das, was die Aktualisierung ausgelöst hat.
{{% /notice %}}

{{% notice style="note" title="Abgeschlossene Aufträge werden noch nicht aufgeräumt" %}}
Der Eintrag eines Auftrags und sein Archiv bleiben beide dauerhaft bestehen, sobald `done` erreicht ist - es gibt noch kein Ablaufdatum oder manuelles Entfernen. Große oder wiederholte Exporte sammeln sich in `/exports` an wie jeder andere Inhalt des Webroots.
{{% /notice %}}
