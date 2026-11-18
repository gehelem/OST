---
title: Installation per Skript
weight: 5
description: "OST auf jedem unterstützten System mit einem einzigen Skript installieren oder aktualisieren"
---

{{% notice style="tip" title="Am besten für Einsteiger" %}}
Noch nie eine Linux-Kommandozeile benutzt? Diese Seite ist genau richtig
für Sie. Die einzige Fähigkeit, die Sie dafür brauchen, ist zu wissen,
wie man ein Terminal öffnet und Text einfügt.
{{% /notice %}}

Ein einziges Skript, `ostserver-setup.sh`, installiert alles Nötige auf
einer Maschine: das OST-Backend, die Weboberfläche, nginx, INDI,
`astrometry.net` und die Dokumentation, die Sie gerade lesen. Dasselbe
Skript übernimmt später auch Aktualisierungen — siehe weiter unten
[Später aktualisieren](#später-aktualisieren).

---

## Bevor Sie beginnen

Sie brauchen:

- Eine **frische Installation** eines der unten aufgeführten Systeme —
  vorher muss nichts weiter daran gemacht werden, das Skript kümmert
  sich selbst um seine eigenen Voraussetzungen.
- **Zugang dazu**: entweder direkt an der Maschine mit Tastatur und
  Bildschirm, oder per SSH von einem anderen Computer aus. In beiden
  Fällen brauchen Sie ein Konto, das `sudo` verwenden kann.

| System | Woher das OST-Paket kommt |
|---|---|
| Ubuntu 24.04 LTS „Noble" (amd64) | GitLab |
| Ubuntu 26.04 LTS „Resolute" (amd64) | GitLab, oder die Launchpad-PPA — Ihre Wahl, das Skript fragt danach |
| Ubuntu 26.04 LTS „Resolute" (arm64 — Raspberry Pi) | Launchpad-PPA |
| Fedora (amd64) | GitLab |
| Arch Linux (amd64) | GitLab |

{{% notice style="note" title="Etwas anderes?" %}}
Verwenden Sie ein anderes System (eine andere Distribution, eine nicht
unterstützte Ubuntu-Version, Raspberry Pi OS ...)? Das Skript prüft das
für Sie und bricht mit einer klaren Meldung ab, wenn es Ihr System
nicht erkennt - kein Risiko, dass es das Falsche tut. Siehe stattdessen
die [Manuelle Installation]({{% relref "manual.de.md" %}}).
{{% /notice %}}

---

## 1. Skript herunterladen

Öffnen Sie ein Terminal (direkt auf der Maschine oder per SSH),
kopieren Sie dann den folgenden Befehl, fügen Sie ihn ein und drücken
Sie Enter:

```bash
wget https://gitlab.ostserver.fr/ost/ostserver/-/raw/main/ostserver-setup.sh
```

Wenn es funktioniert, passiert auf dem Bildschirm nichts — das ist
normal. Eine neue Datei, `ostserver-setup.sh`, befindet sich jetzt in
Ihrem aktuellen Ordner.

---

## 2. Skript ausführen

```bash
chmod +x ostserver-setup.sh
./ostserver-setup.sh
```

So läuft es ab, in dieser Reihenfolge:

1. Es teilt Ihnen mit, welches System es erkannt hat, und warnt Sie
   zuerst, wenn es etwas auf der Maschine bemerkt, das erwähnenswert
   ist (eine bereits bestehende OST-Installation, nginx, das schon für
   etwas anderes da ist ...). An diesem Punkt wird noch nichts
   verändert.
2. Es fragt alles, was es wissen muss, **im Voraus**, alles auf einmal
   — welche Paketquelle (wenn es eine Wahl gibt), welche Version, was
   installiert werden soll (eine vollständige Installation, eine
   minimale, nur das Backend, oder einzelne Komponenten nach Wahl), und
   ob zusätzliche `astrometry.net`-Indexdateien für Setups mit langer
   Brennweite hinzugefügt werden sollen. Ein blauer Bildschirm führt
   durch jede Frage: **Pfeiltasten** zum Bewegen, **Leertaste** zum
   An-/Abwählen, **Tab**, dann **Enter** zum Bestätigen. Wenn Sie sich
   bei den Indexdateien nicht sicher sind, lassen Sie alles abgewählt —
   Sie können sie jederzeit später hinzufügen (siehe
   [Später aktualisieren](#später-aktualisieren)).
3. Von da an erledigt es alles von selbst — Sie müssen nicht zusehen.
   Es fragt möglicherweise einmal nach **Ihrem Passwort**, gleich zu
   Beginn (`sudo`, um Systempakete zu installieren); danach bleibt es
   für den Rest des Durchlaufs authentifiziert, selbst wenn ein Schritt
   eine Weile dauert (das Kompilieren eines Pakets auf Arch oder ein
   großer Download können durchaus mehrere Minuten in Anspruch
   nehmen).
4. Fortschrittsmeldungen laufen über den Bildschirm, während es
   herunterlädt und installiert. Das ist normal und kann je nach
   Internetverbindung einige Minuten dauern.

Ganz am Ende gibt es zwei Adressen aus, zum Beispiel:

```
Web UI: http://192.168.1.42/
Documentation: http://192.168.1.42/documentation/
```

{{% notice style="note" title="Ihre eigene Sprache" %}}
Das Skript spricht Englisch, Französisch, Deutsch, Spanisch und
Italienisch, passend zu der Sprache, die auf Ihrem System bereits
eingestellt ist. Nichts zu konfigurieren.
{{% /notice %}}

---

## 3. Weboberfläche öffnen

Öffnen Sie die erste Adresse (`Web UI: ...`) in einem Webbrowser, von
einem beliebigen Gerät im selben lokalen Netzwerk wie die Maschine, auf
der Sie OST gerade installiert haben. Sie sollten die OST-Oberfläche
sehen.

---

## Später aktualisieren

Führen Sie genau dasselbe Skript erneut aus, auf derselben Maschine,
wann immer Sie aktualisieren möchten. Es erkennt, dass es diese
Maschine bereits eingerichtet hat, zeigt eine kurze Zusammenfassung
dessen, was installiert ist, und aktualisiert das Paket, anstatt
erneut jede Frage zu stellen — das Einzige, was es erneut fragt, ist,
ob Sie weitere `astrometry.net`-Indexdateien hinzufügen möchten.

```bash
./ostserver-setup.sh
```

Wenn Sie die Datei nicht mehr haben, laden Sie sie erneut genauso wie
in Schritt 1 herunter — eine ältere Kopie auszuführen funktioniert
zwar noch, aber die neuesten Korrekturen bekommen Sie nur, wenn Sie sie
vorher frisch herunterladen.

---

{{% notice style="info" title="Mehr Kontrolle gewünscht?" %}}
Dieses Skript trifft sinnvolle Entscheidungen für Sie (SSL deaktiviert,
Standard-Ordnerstruktur, nginx als Webserver). Wenn Sie etwas anderes
benötigen, siehe stattdessen die
[Manuelle Installation]({{% relref "manual.de.md" %}}) — gleiches
Ergebnis, aber jeder Schritt erklärt und anpassbar.
{{% /notice %}}
