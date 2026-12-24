---
title: Nachrichten Client → Server
weight: 50
description: "Alle JSON-Nachrichten, die Clients an den OST-Server senden können"
---

## Nachrichtenformat

Jede Nachricht ist ein JSON-Objekt mit **genau einem Schlüssel der obersten Ebene**, der den Befehl identifiziert. Der Wert ist ein Objekt, dessen Struktur vom Befehl abhängt.

Alle Client-Befehlsschlüssel stehen in **GROSSBUCHSTABEN** (z. B. `DU`, `SV`, `SA`, `GC`).

---

## Befehlsübersicht

| Schlüssel | Beschreibung |
|---|---|
| [`DU`](#du) | Vollständigen Dump anfordern |
| [`XX`](#xx) | Heartbeat / Keepalive |
| [`LO`](#lo) | Anmeldung |
| [`IL`](#il) | Sprache ändern |
| [`SV`](#sv) | Wert eines einzelnen Elements senden |
| [`SA`](#sa) | Alle Elementwerte senden |
| [`DP`](#dp) | Property-Dump anfordern |
| [`I1`](#i1) | Klick auf preicon1 der Property |
| [`I2`](#i2) | Klick auf preicon2 der Property |
| [`I3`](#i3) | Klick auf posticon1 der Property |
| [`I4`](#i4) | Klick auf posticon2 der Property |
| [`J1`](#j1) | Klick auf preicon des Elements |
| [`J2`](#j2) | Klick auf posticon des Elements |
| [`PL`](#pl) | Profil laden |
| [`PS`](#ps) | Profil speichern |
| [`GC`](#gc) | Grid-Zeile erstellen |
| [`GU`](#gu) | Grid-Zeile aktualisieren |
| [`GD`](#gd) | Grid-Zeile löschen |
| [`GF`](#gf) | Grid-Zeile auswählen |
| [`GH`](#gh) | Grid-Zeile nach oben verschieben |
| [`GB`](#gb) | Grid-Zeile nach unten verschieben |
| [`GR`](#gr) | Grid zurücksetzen (leeren) |
| [`CL`](#cl) | Modulkonfiguration laden |
| [`CS`](#cs) | Aktuelle Konfiguration speichern |
| [`CD`](#cd) | Gespeicherte Konfiguration löschen |
| [`CE`](#ce) | Leere gespeicherte Konfiguration erstellen |
| [`CA`](#ca) | Modul einer gespeicherten Konfiguration hinzufügen/aktualisieren |
| [`CK`](#ck) | Modul einer gespeicherten Konfiguration entfernen |
| [`CU`](#cu) | Ausrüstungs-/Optik-Setup einer gespeicherten Konfiguration aktualisieren |
| [`FS`](#fs) | Überwachten Dateiordner wählen |
| [`FA`](#fa) | Webroot-Element der Export-Auswahl hinzufügen/entfernen |
| [`FC`](#fc) | Export-Auswahl leeren |
| [`FZ`](#fz) | Aktuelle Export-Auswahl als neuen Auftrag zippen |
| [`ML`](#ml) | Modul laden |
| [`MK`](#mk) | Modul entladen |
| [`MR`](#mr) | Installierte Modulbibliotheken neu einlesen |
| [`LP`](#lp) | Protokollierte Nachrichten eines oder mehrerer Emitter löschen |
| [`QY`](#qy) | Modul abfragen (Inter-Modul-Mechanismus, nicht für Clients gedacht) |
| [`YA`](#indi) | Eingebetteten INDI-Server starten |
| [`YZ`](#indi) | Eingebetteten INDI-Server stoppen |
| [`YL`](#indi) | INDI-Treiber laden |
| [`YR`](#indi) | INDI-Treiber neu laden |
| [`YS`](#indi) | INDI-Treiber stoppen |
| [`YC`](#indi) | Gerät eines INDI-Treibers verbinden |
| [`YD`](#indi) | Gerät eines INDI-Treibers trennen |
| [`YT`](#indi) | Einen rohen INDI-Prozess auf OS-Ebene beenden (Diagnose) |
| [`YX`](#indi) | Angeschlossene USB-Hardware scannen und passende Treiber starten |
| [`YQ`](#indi) | Angeschlossene USB-Seriell-Geräte für manuelles Pairing auflisten |
| [`YW`](#indi) | Treiber eines USB-Seriell-Geräts bestätigen |
| [`YV`](#indi) | Zuordnung eines USB-Seriell-Geräts aufheben |
| [`YE`](#indi) | Ausrüstung starten (Treiber und Geräte) |
| [`YF`](#indi) | Ausrüstung stoppen |

---

Alle Nachrichten, die ein Modul oder eine Property ansprechen, verwenden folgende Struktur:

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

wobei `m` für *modules* und `p` für *properties* steht.

---

## Sitzungsverwaltung

### `DU` — Vollständigen Dump anfordern {#du}

Muss unmittelbar nach der Verbindung gesendet werden. Der Server antwortet mit einer `d`-Nachricht, die alle Module enthält.

```json
{ "DU": { "language": "fr" } }
```

| Feld | Beschreibung |
|---|---|
| `language` | Bevorzugte Sprache für übersetzte Bezeichnungen (`"en"`, `"fr"`, usw.) |

---

### `XX` — Heartbeat {#xx}

Alle 30 Sekunden zu senden, um die Verbindung aktiv zu halten. Der Server antwortet mit `xx`.

```json
{ "XX": {} }
```

---

### `LO` — Anmeldung {#lo}

Erforderlich, wenn der Server die Zugriffskontrolle aktiviert hat (`grant-client` ist `"-1"` in der Dump-Antwort).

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

### `IL` — Sprache ändern {#il}

Ändert die Sprache der übersetzten Bezeichnungen ohne erneute Verbindung.

```json
{ "IL": { "language": "fr" } }
```

---

## Aktualisierung von Property-Werten

### `SV` — Wert eines einzelnen Elements senden {#sv}

Zu verwenden, wenn `directedit` beim Element `true` ist — sendet den Wert eines einzelnen Elements sofort. Bei einem Element mit `directedit: false` lehnt das Backend es ab (Fehler im Modul-Log, nichts wird angewendet): stattdessen `SA` verwenden.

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

`e` enthält genau ein Paar `Elementname: Wert`.

---

### `SA` — Alle Elementwerte senden {#sa}

Wird verwendet, um alle editierbaren Elemente einer Property auf einmal zu übermitteln (z. B. aus einem Formular). Wird auch verwendet, wenn `directedit` `false` ist.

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

{{% notice style="warning" title="Immer alle Elemente senden" %}}
Ein `SA` muss alle editierbaren Elemente der Property enthalten. Fehlt auch nur eines, wendet das Backend gar nichts an — nicht einmal die vorhandenen Elemente — und protokolliert serverseitig eine Warnung (für den Client sichtbar über eine `l`-Nachricht). Das ist kein Laufzeitfall, der elegant abgefangen werden soll: Es zeigt einen Bug im Client an, der immer den vollständigen Satz an Elementen senden muss.
{{% /notice %}}

---

### `DP` — Property-Dump anfordern {#dp}

Bittet den Server, den vollständigen Zustand einer Property erneut zu senden, als wäre sie gerade (neu) geladen worden — nützlich, um eine Property zu aktualisieren, bei der ein Client eine Desynchronisation vermutet, ohne das ganze Modul neu zu laden. Der Server antwortet mit einer [`ap`]({{% relref "server-messages.de.md" %}}#ap)-Nachricht für genau diese Property.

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

Kein `e`-Feld: `DP` bezieht sich auf die gesamte Property, nicht auf ein einzelnes Element.

---

## Icon-Aktionen {#icon-actions}

`preicon1`/`preicon2`/`posticon1`/`posticon2` (Properties) und `preicon`/`posticon` (Elemente, siehe [Datenmodell]({{% relref "structure.de.md" %}})) sind keine Dekoration: jedes ist eine **klickbare Aktion**. Ein nicht-leerer Wert ist der Name des zu rendernden Google-Fonts-Icons (Material Icons); ein Klick darauf sendet den passenden Befehl unten, **ganz ohne Wert oder Parameter** — ein leeres Payload, das einfach die Property (oder das Element) adressiert. Was die Aktion serverseitig tatsächlich tut (Profil speichern, Profil laden, Prozess starten...), entscheidet allein das Modul; die einzige Aufgabe des Clients ist, das Icon zu rendern und den Klick unverändert weiterzugeben.

Ein **leerer String bedeutet, dass an dieser Stelle kein Icon vorhanden ist** — nichts zu rendern, folglich nichts zu klicken oder zu senden. Für ein leeres Icon-Feld sollte weder ein Platzhalter gerendert noch ein Klick-Handler registriert werden.

### `I1` — Klick auf preicon1 der Property {#i1}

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

### `I2` — Klick auf preicon2 der Property {#i2}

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

### `I3` — Klick auf posticon1 der Property {#i3}

Gleiche Struktur wie `I1` / `I2`.

### `I4` — Klick auf posticon2 der Property {#i4}

Gleiche Struktur wie `I1` / `I2`.

---

### `J1` — Klick auf preicon des Elements {#j1}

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

### `J2` — Klick auf posticon des Elements {#j2}

Gleiche Struktur wie `J1`.

---

## Profilverwaltung

### `PL` — Profil laden {#pl}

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

Der Server antwortet mit einer `fl`-Nachricht (Profil geladen) und sendet anschließend die aktualisierten Property-Werte.

{{% notice style="note" title="Ein vorübergehendes `fc` geht `fl` voraus" %}}
Der Server sendet unmittelbar vor `fl` ein [`fc`]({{% relref "server-messages.de.md" %}}#fs) (nicht gespeicherte Änderungen), als Zwischenschritt beim Laden des Profils, bevor sich die Werte der Property tatsächlich ändern. Ein Client, der auf `fc` reagiert, indem er einen Hinweis auf „nicht gespeicherte Änderungen" anzeigt, sieht diesen für eine Nachricht lang aufblitzen und sich selbst korrigieren, sobald direkt danach `fl` eintrifft — erwartet, kein Bug.
{{% /notice %}}

---

### `PS` — Profil speichern {#ps}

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

Der Server antwortet mit einer `fs`-Nachricht (Profil gespeichert).

---

## Grid-Operationen

Grid-Befehle betreffen eine bestimmte Property innerhalb eines Moduls. Alle verwenden die `m` / `p`-Struktur.

### `GC` — Grid-Zeile erstellen {#gc}

Fügt der Grid eine neue Zeile mit den übergebenen Elementwerten hinzu.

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

Der Server antwortet mit einer `gc`-Nachricht, die den Index der neuen Zeile bestätigt.

{{% notice style="note" title="Jedes `ea` einfach anwenden, wie es kommt — nichts zu hinterfragen" %}}
Das Erstellen einer Grid-Zeile wendet die übermittelten Werte zuerst auf die Basis-Elemente der Property an, fügt dann die Zeile hinzu und sendet `gc`. Das kann mehr als eine `ea`-Nachricht brauchen (eine pro geändertem Basis-Element, nacheinander gesendet — das Senden von `target`/`exposure`/`count` wie oben erzeugt drei separate `ea`-Nachrichten vor dem abschließenden `gc`), aber ein Client muss diese Anzahl nie kennen oder vorhersagen: der Server sendet immer nur genau das, was nötig ist, um den Datastore des Clients korrekt zu halten — nicht mehr und nicht weniger (siehe [Grundsätze der Client-Architektur]({{% relref "client-pattern.de.md" %}})). Jede Nachricht genau so anwenden, wie sie kommt, wie immer — das Ergebnis ist korrekt, egal wie viele Nachrichten es waren.

Der einzige sichtbare Nebeneffekt: eine Property, die gleichzeitig ihre Basis-Elemente und ihr Grid anzeigt (`showElts` und `showGrid` beide aktiv — eine unübliche Kombination), flackert durch diese Zwischenzustände, bevor die neue Zeile erscheint. Das ist der echte Datastore-Zustand, kein Bug, und er löst sich von selbst auf — kein Grund, ihn herauszufiltern oder mit Polling zu umgehen.
{{% /notice %}}

---

### `GU` — Grid-Zeile aktualisieren {#gu}

Aktualisiert eine bestimmte Zeile (nullbasierter Index `i`) mit neuen Elementwerten.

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

### `GD` — Grid-Zeile löschen {#gd}

Löscht die Zeile mit Index `i` (nullbasiert).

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

### `GF` — Grid-Zeile auswählen {#gf}

Fordert den Server auf, eine Grid-Zeile in die editierbaren Elemente der Property zu laden (wird verwendet, wenn eine Zeile zur Bearbeitung angeklickt wird).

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

### `GH` — Grid-Zeile nach oben verschieben {#gh}

Verschiebt die Zeile mit Index `i` um eine Position nach oben.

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

### `GB` — Grid-Zeile nach unten verschieben {#gb}

Verschiebt die Zeile mit Index `i` um eine Position nach unten.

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

### `GR` — Grid zurücksetzen {#gr}

Leert das gesamte Grid einer Property (alle Zeilen entfernt) — nicht nur eine einzelne Zeile wie `GD`. Der Server sendet daraufhin [`gr`]({{% relref "server-messages.de.md" %}}#gr).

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

Kein `i`-Feld: `GR` bezieht sich auf das gesamte Grid, nicht auf eine einzelne Zeile.

---

## Modul-Lebenszyklus

### `CL` — Konfiguration laden {#cl}

Lädt alle Module einer gespeicherten Konfiguration (Liste in `controllerdata.availableconfs`, siehe [Controller]({{% relref "controller.de.md" %}})) und startet dann die Treiber ihrer Ausrüstung genauso, wie es [`YE`](#indi) täte — siehe [Konfigurations-Setups]({{% relref "controller.de.md" %}}#configuration-setups). Eine Konfiguration ohne festgelegte Ausrüstung startet keinen Treiber, und der Server protokolliert stattdessen eine Warnung.

```json
{ "CL": { "name": "modules" } }
```

---

### `CS` — Aktuelle Konfiguration speichern {#cs}

Speichert die Menge der aktuell geladenen Module unter dem angegebenen Namen (`GlobalDatastore` ist nie enthalten).

```json
{ "CS": { "name": "modules" } }
```

`setup` (optional) ist das Setup der Konfiguration: eine Zeile von `equipments` und zwei Zeilen von `optics`, nach Name. Es wird gespeichert, wenn `equipment` nicht leer ist; ohne dieses Feld bleibt das gespeicherte Setup erhalten. Siehe [Konfigurations-Setups]({{% relref "controller.de.md" %}}#configuration-setups).

```json
{ "CS": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `CD` — Gespeicherte Konfiguration löschen {#cd}

Entfernt eine gespeicherte Konfiguration (und ihr eventuelles Setup) aus der Datenbank des Servers. Rührt nicht an, was gerade geladen/aktiv ist - nur der gespeicherte Datensatz verschwindet. War die gelöschte Konfiguration `controllerdata.currentconf`, wird dieses Feld geleert (leere Zeichenkette).

```json
{ "CD": { "name": "modules" } }
```

---

### `CE` — Leere Konfiguration erstellen {#ce}

Erstellt eine neue gespeicherte Konfiguration ohne Module - anders als `CS`, das immer speichert, was gerade geladen ist, schreibt dies direkt einen leeren Datensatz, damit die Konfiguration danach mit `CA` aufgebaut werden kann, ohne was gerade läuft zu stören. Wird abgelehnt (mit einem Fehler im Server-Log), wenn bereits eine Konfiguration dieses Namens existiert.

`setup`, gleiche Form wie bei `CS`, ist erforderlich: eine Konfiguration ohne Module existiert nur über ihren Setup-Datensatz (`equipment`/`optic`/`guideoptic`), ein nicht leeres `setup.equipment` ist daher zwingend - sonst wird die Anfrage abgelehnt.

```json
{ "CE": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `CA` — Modul einer Konfiguration hinzufügen/aktualisieren {#ca}

Fügt ein Moduleintrag (`label`/`type`/`profile`, gleiche Felder wie bei `ML`/`availableconfs`) einer gespeicherten Konfiguration direkt hinzu oder aktualisiert ihn, ohne sie zu laden oder die Modulinstanz zu berühren, die gerade anderswo unter demselben Label läuft. `label` und `type` sind erforderlich; `profile` darf leer sein.

```json
{ "CA": { "name": "Sim", "label": "guider", "type": "guider", "profile": "default" } }
```

---

### `CK` — Modul einer Konfiguration entfernen {#ck}

Entfernt einen Moduleintrag (nach `label`) direkt aus einer gespeicherten Konfiguration, gleiche Logik wie bei `CA` oben.

```json
{ "CK": { "name": "Sim", "label": "guider" } }
```

---

### `CU` — Setup einer Konfiguration aktualisieren {#cu}

Aktualisiert nur das Setup `equipment`/`optic`/`guideoptic` einer gespeicherten Konfiguration (gleiche Form wie bei `CS`), ohne ihre Modulliste oder die laufende Sitzung zu berühren. `setup.equipment` ist erforderlich - sonst wird die Anfrage abgelehnt, gleiche Regel wie bei `CE`.

```json
{ "CU": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `ML` — Modul laden {#ml}

Fordert den Server auf, ein Modul dynamisch zu laden. Diese Befehle richten sich an den Controller: der Payload verwendet **nicht** den `m`/`p`-Umschlag.

```json
{ "ML": { "lib": "focus", "label": "MyFocuser", "profile": "default" } }
```

| Feld | Beschreibung |
|---|---|
| `lib` | Bibliothek des Moduls, **ohne** das Präfix `libost` (der Server fügt es hinzu): `focus` für `libostfocus`. Die verfügbaren Bibliotheken sind die Schlüssel von `controllerdata.libraries` |
| `label` | Label dieser Instanz; der **Modulname** ist dieses Label ohne Leerzeichen. Ist ein Modul dieses Namens bereits geladen, wird die Anfrage abgelehnt |
| `profile` | Name des zu ladenden Profils (optional) |

{{% notice style="warning" title="Keinen controllerdata.libraries-Schlüssel unverändert übernehmen" %}}
Die Schlüssel von `controllerdata.libraries` sind bereits präfigiert (`libostfocus`, `libostdummy`...). Der Server stellt `libost` bedingungslos erneut voran, sodass ein direkt weitergereichter Schlüssel doppelt präfigiert wird und fehlschlägt:

```json
{ "ML": { "lib": "libostdummy", "label": "MyDummy" } }
```
```
Error loading library MyDummy - Cannot load library libostlibostdummy: cannot open shared object file: No such file or directory
```

Das Präfix `libost` zuerst vom Schlüssel entfernen (dieselbe Transformation, auf die sich die Schlüsselkonvention von `profiles` stützt, siehe [Controller-Daten]({{% relref "controller.de.md" %}})):

```json
{ "ML": { "lib": "dummy", "label": "MyDummy" } }
```
{{% /notice %}}

---

### `MK` — Modul entladen {#mk}

Fordert den Server auf, ein laufendes Modul zu entladen, bezeichnet durch seinen Namen.

```json
{ "MK": { "name": "MyFocuser" } }
```

`GlobalDatastore` kann nicht entladen werden: die Anfrage wird abgelehnt (Fehlermeldung in den Logs).

---

### `MR` — Installierte Modulbibliotheken neu einlesen {#mr}

Fordert den Server auf, die Beschreibung jeder installierten Modulbibliothek neu zu lesen und danach `controllerdata.libraries` erneut zu veröffentlichen. Keine Nutzdaten.

```json
{ "MR": {} }
```

Beim Start liest der Server die Beschreibung jeder Bibliothek nur einmal: sie wird in seiner Datenbank gehalten (Tabelle `MODULELIBS`) und nur für eine neue oder geänderte Bibliothek (Größe, Änderungszeit) oder nach einem Server-Update neu gelesen; eine verschwundene Bibliothek wird vergessen. `MR` liest sie alle neu, unabhängig davon, was die Datenbank sagt — etwa für eine Modulbibliothek, die installiert oder ersetzt wurde, während der Server läuft. Bereits geladene Module sind nicht betroffen.

---

## Modul abfragen

### `QY` — Modul abfragen {#qy}

{{% notice style="warning" title="Inter-Modul-Kommunikation, keine Client-Funktion" %}}
`QY`/`qa` existiert in erster Linie, damit ein Modul einem anderen Modul intern eine Frage stellen kann (ein Modul, das `Basemodule::otherModuleQuery()` aufruft, läuft über denselben Mechanismus). Ein Client kann technisch auch `QY` senden — die Hülle ist identisch — aber dafür gibt es heute keinen etablierten Anwendungsfall auf Client-Seite. Hier der Vollständigkeit halber dokumentiert, und weil es relevant sein wird, wenn dokumentiert wird, wie man ein Modul baut — nicht als etwas, worauf ein Client eine Funktion aufbauen sollte.
{{% /notice %}}

Generischer, pro Modul definierter Anfrage-/Antwort-Mechanismus: einem Modul eine benannte Frage mit Parametern stellen, eine benannte Antwort über [`qa`]({{% relref "server-messages.de.md" %}}#qa) zurückerhalten. Welche Anfragenamen ein Modul tatsächlich versteht (falls überhaupt), entscheidet allein das Modul — das Protokoll definiert nur die Hülle. Zu beachten: keine `p`-Hülle hier, `QY` adressiert das Modul selbst, nicht eine seiner Properties.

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

{{% notice style="note" title="Noch nicht viel zu sehen" %}}
Heute implementiert nur das Modul `Sequencer` eine echte Antwort (`profileduration`), intern genutzt vom Planner-Modul. Kein anderes ausgeliefertes Modul antwortet bislang sinnvoll auf irgendeinen Anfragenamen.
{{% /notice %}}

---

## Dateisystem

### `FS` — Überwachten Ordner wählen {#fs}

Bestimmt den Ordner, dessen Dateiliste der Server veröffentlicht (siehe [Dateisystem]({{% relref "controller.de.md" %}}#fichiers)). Der Pfad ist **relativ zum Webroot**; die leere Zeichenkette bezeichnet das Wurzelverzeichnis.

```json
{ "FS": { "folder": "/Sequencer/gam Cyg/LIGHT/Luminance" } }
```

Die Änderung gilt **global für den Server** (alle Clients sehen die neue Liste). Der Pfad wird nicht validiert: ein nicht existierender Ordner ergibt eine leere Liste.

### `FA` — Ein Element der Export-Auswahl umschalten {#fa}

Fügt einen Webroot-Pfad (Datei oder Ordner, gleiche Konvention wie `folders`/`files`) der serverweiten Export-Auswahl hinzu oder entfernt ihn daraus (siehe [Dateiexport]({{% relref "controller.de.md" %}}#file-export)).

```json
{ "FA": { "item": "/Sequencer/gam Cyg/LIGHT/Luminance", "selected": true } }
```

### `FC` — Export-Auswahl leeren {#fc}

```json
{ "FC": {} }
```

### `FZ` — Export-Auswahl zippen {#fz}

Erstellt einen Schnappschuss der aktuellen Auswahl und startet einen neuen Zip-Auftrag. Die Auswahl selbst bleibt unverändert, sodass sofort ein weiteres `FZ` für einen zweiten, unabhängigen Auftrag aus derselben (oder inzwischen angepassten) Auswahl gesendet werden kann.

```json
{ "FZ": {} }
```

---

## Protokolle

### `LP` — Protokollierte Nachrichten löschen {#lp}

Entfernt jeden Verlaufseintrag, der von einem oder mehreren Emittern protokolliert wurde - einem Modul, aber auch einem Nicht-Modul-Kontext wie `CT` (Controller) oder `GlobalDatastore` selbst. Der Server antwortet, indem er jedem verbundenen Client seine eigene, frisch neu übersetzte [`lr`]({{% relref "server-messages.de.md" %}}#lr)-Nachricht mit dem vollständigen verbleibenden Verlauf sendet - Clients ersetzen ihre eigene Protokollliste vollständig, statt Einträge selbst zu entfernen.

```json
{ "LP": { "sources": ["Focus", "CT"] } }
```

| Feld | Beschreibung |
|---|---|
| `sources` | Array von Emitter-Namen (dieselben Zeichenketten wie im `c`-Feld eines Protokolleintrags), deren Nachrichten entfernt werden sollen |

---

## Steuerung des eingebetteten INDI-Servers {#indi}

`YA` bis `YD` sowie `YX`, `YQ`, `YW` und `YV` sind nur verfügbar, wenn der Server über eine eingebettete INDI-Instanz verfügt. `YT` ist die Ausnahme - siehe unten.

| Befehl | Beschreibung |
|---|---|
| `YA` | Eingebetteten INDI-Server starten |
| `YZ` | Eingebetteten INDI-Server stoppen |
| `YL` | INDI-Treiber laden (`{"YL": {"driver": "<binary>"}}`) |
| `YR` | INDI-Treiber neu laden (`{"YR": {"driver": "<binary>"}}`) |
| `YS` | INDI-Treiber stoppen (`{"YS": {"driver": "<binary>"}}`) |
| `YC` | Gerät eines INDI-Treibers verbinden (`{"YC": {"driver": "<binary>"}}`) |
| `YD` | Gerät eines INDI-Treibers trennen (`{"YD": {"driver": "<binary>"}}`) |
| `YT` | Einen rohen `indiserver`-/`indi_*`-Prozess auf OS-Ebene per PID beenden (`{"YT": {"pid": <pid>}}`) |
| `YX` | Angeschlossene USB-Hardware scannen und jeden zu einem bekannten Gerät passenden Treiber starten (`{"YX": {}}`) |
| `YQ` | Aktuell angeschlossene USB-Seriell-Geräte auflisten, für manuelles Pairing (`{"YQ": {}}`) |
| `YW` | Treiber eines USB-Seriell-Geräts bestätigen (`{"YW": {"key": "<pairingKey>", "port": "<devnode>", "binary": "<binary>"}}`) |
| `YV` | Zuordnung eines USB-Seriell-Geräts aufheben (`{"YV": {"key": "<pairingKey>"}}`) |
| `YE` | Treiber einer Ausrüstung starten und ihre Geräte verbinden (`{"YE": {"name": "<Ausrüstungsname>"}}`) |
| `YF` | Treiber einer Ausrüstung stoppen (`{"YF": {"name": "<Ausrüstungsname>"}}`) |

`YA` und `YZ` haben keinen Payload (`{"YA": {}}`). Bei `YL`, `YR`, `YS`, `YC` und `YD` ist `driver` das Feld `binary` eines Eintrags aus `controllerdata.indidrivers`. Bei `YT` ist `pid` das Feld `pid` eines Eintrags aus `controllerdata.systemwatcher.indiosprocesses`.

`YX`, `YQ`, `YW` und `YV` sind die Befehle zur automatischen Hardware-Erkennung — siehe [Automatische Hardware-Erkennung]({{% relref "controller.de.md" %}}#hardware-auto-detect) für das vollständige Bild. Kurz gesagt: `YX` hat keinen Payload und startet, genau wie `YL` es täte, jeden Treiber, der zur gefundenen USB-Hardware passt. `YQ` (ebenfalls ohne Payload) listet USB-Seriell-Geräte in `controllerdata.serialdevices` auf, da sich ein generischer Adapter allein anhand seiner Vendor-/Product-ID nicht identifizieren lässt. `YW` hinterlegt den Treiber eines Geräts: `key` und `port` stammen aus `pairingKey` und `devnode` des passenden Eintrags in `controllerdata.serialdevices`, `binary` wird auf dieselbe Weise gewählt wie bei `YL`. `YV` macht eine `YW`-Zuordnung allein anhand von `key` rückgängig - es vergisst nur den Eintrag, ein für dieses Gerät bereits gestarteter Treiber läuft weiter (`YS` stoppt ihn bei Bedarf separat).

`YE` und `YF` erhalten den `name` einer Zeile des GlobalDatastore-Grids `equipments`. `YE` startet bei Bedarf den eingebetteten INDI-Server, startet jeden Treiber der Ausrüstung nacheinander und verbindet ihre Geräte. `YF` stoppt diese Treiber. Die gestartete Ausrüstung steht in `controllerdata.activeequipment` — siehe [Ausrüstungen]({{% relref "controller.de.md" %}}#equipment-rigs).

{{% notice style="tip" title="YW setzt auch den Port des Geräts, bevor es sich verbindet" %}}
Sobald der über `YW` gestartete Treiber sein Gerät registriert, setzt der Server dessen INDI-Eigenschaft `DEVICE_PORT` auf den gepaarten Port, bevor eine automatische Verbindung stattfindet — hier ist nichts für einen Client zu tun, das geschieht vollständig serverseitig.
{{% /notice %}}

{{% notice style="tip" title="Einen Treiber laden verbindet auch sein Gerät" %}}
`YL` startet den Prozess des Treibers. Sobald sich sein Gerät am Bus anmeldet, verbindet der Server es selbst (INDI-Eigenschaft `CONNECTION.CONNECT`) und lässt es danach seine gespeicherte Konfiguration laden. `YC`/`YD` bleiben verfügbar, um von Hand zu verbinden oder zu trennen. Wie `YA`/`YZ` haben `YC`/`YD` keine eigene Bestätigung (siehe Warnung oben): `controllerdata.indiactivedrivers[].connection` (`connected`, `connecting`, `disconnected`, `error`, `unknown`) lesen, um zu wissen, ob jedes Gerät verbunden ist, und `controllerdata.indidriverstatus` für den Treiberprozess.
{{% /notice %}}

{{% notice style="warning" title="YT funktioniert auch wenn controllerdata.indiserver N ist" %}}
Im Gegensatz zu allen anderen Befehlen dieser Tabelle hängt `YT` nicht davon ab, dass der Server seine eigene eingebettete INDI-Instanz verwaltet - es wirkt direkt auf einen OS-Prozess per PID, nicht auf die Treiberverwaltung des Servers. Das ist Absicht: Es ist ein Diagnose-/Reparaturwerkzeug, das einen verwaisten `indiserver`-/`indi_*`-Prozess unabhängig von dessen Herkunft aufräumen soll, auch einen, den der Server selbst nie gestartet hat. Der Server vertraut der übergebenen PID nie blind: Er liest selbst `/proc/<pid>/cmdline` erneut aus und verweigert das Beenden, wenn das Binary nicht `indiserver` ist oder nicht mit `indi_` beginnt, unabhängig von der vom Client gesendeten Bezeichnung.
{{% /notice %}}

---

## Zusammenfassung der Zugriffskontrolle

| Grant-Wert des Servers | Erlaubte Befehle |
|---|---|
| `grant-client: "1"` | Alle Befehle |
| `grant-client: "0"` | Nur `DU`, `LO`, `IL` |
| `grant-client: "-1"` | Nur `LO` (Authentifizierung erforderlich) |

Befehle, die ohne ausreichende Rechte gesendet werden, werden vom Server stillschweigend ignoriert.
