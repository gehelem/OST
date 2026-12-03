---
title: Meteo
weight: 65
description: Watches and graphs any INDI device property over time
---

## Role

The Meteo module watches a chosen set of INDI device/property/element values - typically a weather station's temperature, humidity, cloud cover or wind readings, but any numeric widget on the bus works - and records them over time into a shared history graph. It has no fixed device of its own: any already-connected device's properties are fair game.

## Required devices

None directly - Meteo reads from whatever devices are already connected through other modules (a weather station, most commonly).

## Parameters

| Parameter | Description |
|---|---|
| **Refresh interval (s)** | How often the watched values are sampled and added to the history |
| **Keep x values** | How many history points to retain per watched value |

## Watching a value

**Indi widgets to search** lets you look up a device/property/element by typing part of its id or label; picking a match adds it to **Indi widgets to watch**. Each watched entry can optionally be plotted on the **Common graph** (a shared chart overlaying every entry that opts in) with its own RGB color. **Reset** (in **Actions**) clears the recorded history.
