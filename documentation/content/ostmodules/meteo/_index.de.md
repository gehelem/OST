---
title: Meteo
weight: 65
description: Beobachtet und zeichnet beliebige INDI-Geräteeigenschaften über die Zeit auf
---

## Aufgabe

Das Meteo-Modul beobachtet eine gewählte Menge von INDI-Geräte-/Eigenschafts-/Elementwerten — typischerweise die Temperatur-, Feuchtigkeits-, Bewölkungs- oder Windmessungen einer Wetterstation, aber jedes numerische Widget auf dem Bus funktioniert — und zeichnet sie über die Zeit in einem gemeinsamen Verlaufsgraphen auf. Es hat kein eigenes festes Gerät: Die Eigenschaften jedes bereits verbundenen Geräts kommen in Frage.

## Benötigte Geräte

Keine direkt — Meteo liest von allen Geräten, die bereits über andere Module verbunden sind (meist eine Wetterstation).

## Parameter

| Parameter | Beschreibung |
|---|---|
| **Aktualisierungsintervall (s)** | Wie oft die beobachteten Werte abgetastet und dem Verlauf hinzugefügt werden |
| **x Werte behalten** | Wie viele Verlaufspunkte pro beobachtetem Wert aufbewahrt werden |

## Einen Wert beobachten

**Zu suchende Indi-Widgets** ermöglicht das Nachschlagen eines Geräts/einer Eigenschaft/eines Elements durch Eingabe eines Teils seiner ID oder Bezeichnung; die Auswahl eines Treffers fügt ihn zu **Zu beobachtende Indi-Widgets** hinzu. Jeder beobachtete Eintrag kann optional im **Gemeinsamen Graphen** (einem gemeinsamen Diagramm, das jeden daran teilnehmenden Eintrag überlagert) mit seiner eigenen RGB-Farbe dargestellt werden. **Zurücksetzen** (in **Aktionen**) löscht den aufgezeichneten Verlauf.
