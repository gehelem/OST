---
title: Modulentwicklung
weight: 20
description: "Wie man ein OST-Modul schreibt: von den Grundlagen des Frameworks bis zu Modulen, die INDI-Hardware steuern"
---

Dieser Abschnitt dokumentiert, wie man ein OST-Modul schreibt — den Baustein, der eine Funktionalität (Hardwaresteuerung, Verarbeitung, Geschäftslogik) dem Rest des Servers und den verbundenen Clients zur Verfügung stellt.

Der Inhalt ist in drei Kapitel gegliedert, die Einsteiger der Reihe nach durcharbeiten sollten:

1. **[Die Grundlagen]({{% relref "basics/_index.de.md" %}})** — alles, was keine Hardware erfordert: das Grundgerüst eines Moduls, das Datenmodell (Properties/Elemente), die Mechanismen des Frameworks (automatische Aktualisierung, Grids, Graphen, Wertelisten, Profile) und die Master/Slave-Beziehung zwischen Modulen.
2. **[INDI-Module]({{% relref "indi-modules/_index.de.md" %}})** — was hinzukommt, wenn ein Modul tatsächlich ein INDI-Device steuert (Kamera, Montierung, Filterrad...).
3. **[Sonstiges]({{% relref "misc/_index.de.md" %}})** — was in keine der beiden vorherigen Kategorien passt.

Jedes Konzept wird durch ein echtes, minimales Beispielmodul aus dem Repository [`ost/ostmodules`](https://gitlab.ostserver.fr/ost/ostmodules) veranschaulicht, das für diese Dokumentation gebaut wurde und zum Lesen, Kopieren und Verändern gedacht ist.

{{% children description="true" %}}
