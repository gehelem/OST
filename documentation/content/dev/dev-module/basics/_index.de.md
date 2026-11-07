---
title: Die Grundlagen
weight: 10
description: "Das OST-Modul-Framework ganz ohne Hardware: Grundgerüst, Properties, Aktualisierung, Grids, Graphen, Wertelisten, Profile, Master/Slave-Beziehung"
---

Dieses Kapitel behandelt alles, was ein OST-Modul **ohne ein INDI-Device zu steuern** tun kann — was bereits den Kern des Frameworks ausmacht: das Datenmodell (Properties und Elemente), wie man auf einen Schreibzugriff reagiert, wie man dieses Modell dynamisch aufbaut oder verändert, die verfügbaren Elementtypen, Grids und Graphen, Wertelisten, die Persistenz in Profilen, und wie zwei Module zusammenarbeiten (Master/Slave).

Jede Seite stützt sich auf ein echtes, minimales Beispielmodul aus dem Repository [`ost/ostmodules`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples) — frei zu lesen, zu laden und zu verändern.

{{% children description="true" %}}
