---
title: Einen Absturz debuggen
weight: 32
description: "Debug-Symbole installieren, Core Dumps aktivieren und einen Absturz mit gdb analysieren"
---

`ostserver` und `ostserver-complete` werden ohne Debug-Informationen ausgeliefert (stripped), um das Paket klein zu halten. Ein separates Paket, `ostserver-dbgsym`, enthält diese Debug-Informationen ausgelagert in eigene, über die build-id indexierte Dateien — derselbe Mechanismus, den Debians eigene automatische `-dbgsym`-Pakete verwenden. Installieren Sie es, wenn Sie nach einem Absturz einen echten, aufgelösten Backtrace brauchen statt einer Wand von `??`-Adressen.

---

## 1. ostserver-dbgsym installieren

Laden Sie es von derselben Quelle herunter wie `ostserver`/`ostserver-complete`, nach derselben Namenskonvention `<paket>_<kanal>_<suffix>` (siehe [Manuelle Installation]({{% relref "manual.de.md" %}})):

```bash
DEB=ostserver-dbgsym_latest_2604_amd64.deb   # Ubuntu 26.04 (Resolute)
# DEB=ostserver-dbgsym_latest_2404_amd64.deb # Ubuntu 24.04 (Noble)
# DEB=ostserver-dbgsym_latest_2204_amd64.deb # Ubuntu 22.04 (Jammy)

wget "https://gitlab.ostserver.fr/api/v4/projects/1/packages/generic/latest/latest/${DEB}"
sudo apt install -y "./${DEB}"
```

{{% notice style="warning" title="Muss exakt zur installierten Version passen" %}}
Debug-Symbole werden einem Binary über die build-id zugeordnet, nicht über den Namen — eine abweichende Version löst nichts auf. Wenn Sie einem bestimmten Release-Tag folgen statt `latest`, laden Sie das dbgsym-Paket für genau dieses Tag herunter und installieren Sie es bei jedem Update von `ostserver`/`ostserver-complete` neu.
{{% /notice %}}

{{% notice style="note" title="Installation über das Launchpad-PPA?" %}}
Diese Seite behandelt das von GitLab heruntergeladene Paket. Das Launchpad-PPA erzeugt seine Debug-Symbole stattdessen über Ubuntus eigenen automatischen ddebs-Mechanismus, getrennt vom Haupt-PPA veröffentlicht — hier nicht behandelt.
{{% /notice %}}

`ostserver-dbgsym` ist umfangreich (es enthält *nur* Debug-Informationen) und nur während einer aktiven Untersuchung nützlich — `sudo apt remove ostserver-dbgsym`, sobald Sie fertig sind.

---

## 2. Core Dumps für den Dienst aktivieren

Standardmäßig hinterlässt ein abstürzender `ostserver` möglicherweise nichts, was man sich ansehen könnte. Die einfachste Lösung ist `systemd-coredump`, da `ostserver` bereits als systemd-Dienst läuft:

```bash
systemctl status systemd-coredump.socket
```

Falls nicht installiert:

```bash
sudo apt install systemd-coredump
```

Stellen Sie dann sicher, dass der Dienst selbst einen Dump erzeugen darf:

```bash
sudo systemctl edit ostserver.service
```

Hinzufügen:

```ini
[Service]
LimitCORE=infinity
```

Speichern, dann neu laden und neu starten:

```bash
sudo systemctl daemon-reload
sudo systemctl restart ostserver
```

---

## 3. Den Prozess manuell starten (um einen Absturz live zu reproduzieren)

Um einen Absturz im Moment seines Auftretens abzufangen statt darauf zu warten, stoppen Sie den Dienst und starten Sie dasselbe Binary mit denselben Argumenten unter `gdb`, mit demselben Benutzer:

```bash
sudo systemctl stop ostserver

sudo -u ostserver bash -c '
  grep -v "^[[:space:]]*#" "$HOME/.ost/ostserver.parms" 2>/dev/null \
    | grep -v "^[[:space:]]*$" \
    | xargs -d "\n" gdb --args /usr/bin/ostserver
'
```

Dies verwendet exakt dieselbe Argument-Verarbeitung wie `ostserver.service` selbst (siehe [Den ostserver-Dienst verwalten]({{% relref "service.de.md" %}})), sodass sich der manuelle Start wie der echte Dienst verhält. In `gdb`:

```
(gdb) run
```

Reproduzieren Sie den Absturz. Sobald er auftritt:

```
(gdb) bt full
```

Wenn Sie fertig sind, starten Sie den echten Dienst wieder:

```bash
sudo systemctl start ostserver
```

---

## 4. Einen bereits aufgetretenen Absturz analysieren

Mit installiertem `systemd-coredump` (Schritt 2) wird jeder Absturz automatisch erfasst — nichts weiter zu konfigurieren:

```bash
coredumpctl list ostserver
coredumpctl debug ostserver
```

`coredumpctl debug` öffnet direkt `gdb` auf dem letzten Dump, mit Symbolen, die automatisch aus `ostserver-dbgsym` über die build-id aufgelöst werden. Von dort aus:

```
(gdb) bt full
(gdb) thread apply all bt
```

{{% notice style="tip" title="Kein systemd-coredump?" %}}
Ohne es hinterlässt ein Absturz nur dann eine Core-Datei, wenn `ulimit -c` es erlaubt und `kernel.core_pattern` auf einen sinnvollen Ort zeigt — öffnen Sie diese Datei dann direkt:

```bash
gdb /usr/bin/ostserver /path/to/core-file
```

`gdb` findet die passende `.debug`-Datei unter `/usr/lib/debug/.build-id/` auf dieselbe Weise, ohne zusätzliche Option.
{{% /notice %}}

Die Ausgabe von `bt full` (oder `thread apply all bt` bei einem Absturz mit mehreren Threads) ist das, was es zu behalten lohnt — das ist der Teil, den man einem Bugreport beifügt.
