---
title: Stacker
weight: 85
description: Stackt eingehende Frames live zu einem laufenden Summenbild
---

## Aufgabe

Das Stacker-Modul stackt live einen Strom von Frames — aus der BLOB-Ausgabe der Kamera selbst oder aus einem beobachteten Ordner — zu einem einzigen Summenbild, das bei jedem neu eintreffenden Frame aktualisiert wird. Es läuft als kleine Pipeline (Vorverarbeitung → Ausrichten+Stacken → Nachverarbeitung → Speichern), wobei jede Stufe ihren eigenen Thread hat, sodass ein langsamer Schritt niemals die bereits dahinter wartenden Frames blockiert.

## Benötigte Geräte

| Gerät | Rolle |
|---|---|
| Kamera | Quelle der eingehenden Frames, wenn **Kamera-BLOB** die Eingabequelle ist |

## Eingabequelle

**Eingabequelle** ist entweder **Kamera-BLOB** (Frames, die direkt vom Kameragerät aufgenommen werden) oder **Ordner überwachen** (jede FITS-Datei, die von einem anderen Werkzeug oder Modul im **Pfad des überwachten Ordners** abgelegt wird). Beide Modi versorgen dieselbe Pipeline.

## Vorverarbeitung

Vor dem Stacken kann auf einen Frame optional **Hot Pixels entfernen** angewendet werden (ersetzt einen Pixel, der deutlich heller ist als der Mittelwert seiner Nachbarn, durch diesen Mittelwert) und/oder **Master-Dark subtrahieren** (subtrahiert einen Master-Dark-Frame, der aus dem **Master-Dark-Pfad** geladen wird, wobei auf null begrenzt wird, statt negativ werden zu dürfen).

## Ausrichtung

**Frames vor dem Stacken ausrichten** registriert jeden Frame gegenüber dem ersten Frame der Sitzung, bevor er aufsummiert wird, wobei entweder **Sternerkennung (SEP)** oder **Merkmalsabgleich (OpenCV)** als **Ausrichtungsmethode** verwendet wird. Ein Frame, dessen Ausrichtung fehlschlägt oder der nicht der Referenzbildform der Sitzung entspricht, wird verworfen, statt den Stack zu verderben.

## Eine Sitzung ausführen

**Play** startet (oder setzt fort) das Stacken; **Pause** nimmt keine neuen Frames mehr an, ohne den Akkumulator zurückzusetzen, sodass ein späteres **Play** weiterhin zum selben Stack hinzufügt; **Stop** setzt den Akkumulator für eine neue Sitzung beim nächsten **Play** zurück; **Zustand** meldet idle/running/paused/stopping (bei Stop wartet das Stacken weiterhin, bis ein laufender Speichervorgang abgeschlossen ist, bevor es tatsächlich in Idle übergeht). **Status** meldet außerdem die Warteschlangentiefe und den Beschäftigt-/Leerlaufzustand jeder Pipeline-Stufe, nützlich um zu sehen, wo sich ein langsamer Schritt aufstaut. **Stack** meldet, wie viele Frames in das aktuelle Ergebnis integriert wurden, und **Bild** ist das live gestackte Ergebnis selbst.
