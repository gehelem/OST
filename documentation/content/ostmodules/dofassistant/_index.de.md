---
title: Dof Assistant
weight: 45
description: Erzeugt und führt Dark/Offset- und Flat-Kalibrierbild-Bibliotheken aus
---

## Aufgabe

Das Dof-Assistant-Modul erstellt und führt Kalibrierbild-Sequenzen für eine Kamera aus: Dark/Offset-(Bias-)Bibliotheken über ein Raster von Temperaturen und Belichtungs-/Gain-/Offset-Einstellungen, sowie Flat-Bibliotheken mit einer automatischen Belichtungskalibrierschleife, die ein vorgegebenes mittleres ADU-Band anstrebt. Es ersetzt das ältere, inzwischen entfernte Modul „darkassist".

## Benötigte Geräte

| Gerät | Rolle |
|---|---|
| Kamera | Nimmt jedes Kalibrierbild auf |
| Filterrad | Wählt den Filter für jede Flat-Sequenzzeile |

## Dark/Offset-Bibliothek

Die Raster **Temperaturen**, **Belichtungen**, **Gains** und **Offsets** enthalten jeweils eine Liste von Kandidatenwerten. **Erstellen**/**Anhängen** (in **Generieren**) bauen das Raster **Sequenz** als vollständiges Kreuzprodukt dieser vier Listen auf, versehen mit dem gewählten **Trame-Typ** und der **Anzahl** der Aufnahmen pro Zeile — der schnellste Weg, um eine ganze Dark/Offset-Bibliothek über mehrere Temperaturen und Gain-/Offset-Kombinationen in einem Durchgang abzudecken. **Sequenz löschen** leert sie.

**Sequenz starten** führt jede Zeile von **Sequenz** in Reihenfolge aus und befüllt **Live-Sequenz** mit dem Status und dem Aufnahmefortschritt jeder Zeile; **Sequenz abbrechen** stoppt sie.

## Flat-Bibliothek

**Flat-Parameter** enthält die für den gesamten Flat-Durchlauf gemeinsamen Einstellungen: Temperatur, Gain, Offset, Anzahl der Aufnahmen und eine Startbelichtung. **Filter** listet die eigenen Slots des Filterrads als Ein-/Aus-Schalter auf — für jeden eingeschalteten wird ein Flat aufgenommen. **Flats starten** baut aus diesen Einstellungen eine Zeile **Live-Sequenz** (Flats) pro ausgewähltem Filter auf und führt sie der Reihe nach aus: Für jede Zeile macht die Kalibrierschleife eine Testaufnahme bei der aktuellen Belichtung, misst deren mittlere ADU und passt die Belichtung an, um sich dem in **Flat-Kalibrierung** definierten Zielband (**Soll-ADU niedrig/hoch**, als Prozentsatz der maximalen ADU für die konfigurierte **Bittiefe**) anzunähern, und gibt nach **Max. Kalibrieraufnahmen** auf, wobei die zuletzt versuchte Belichtung verwendet wird, falls das Band nie erreicht wird. **Kamerakühlung aktivieren** fordert die Zieltemperatur der Zeile an und wartet darauf, bevor aufgenommen wird — sowohl für die Dark/Offset- als auch für die Flat-Sequenz. **Flats abbrechen** stoppt den Durchlauf; **Live-Sequenz** meldet für jede Zeile die Belichtung, auf die die Schleife konvergiert ist, und die zuletzt gemessene mittlere ADU.

## Fortschritt

Die Gruppe **Fortschritt** verfolgt den Durchlauf als Ganzes (**Warteschlange**) und die aktuelle Zeile (**Zeile**), während eine der beiden Sequenzen läuft.
