---
title: giveMeALocation/giveMeAnImage einzeln verwendet
weight: 60
description: "Die Bausteine, die defineMeAsXxx() bündelt, direkt aufgerufen, wenn ein Modul nur einen davon will"
---

[Fertige Familien]({{% relref "../indi-modules/families.de.md" %}}) zeigt, wie `defineMeAsImager()`/`defineMeAsNavigator()`/`defineMeAsPlanner()` jeweils mehrere kleinere `giveMeAn...()`-Bausteine auf einmal bündeln (`giveMeAnOptic()`, `giveMeAnImage()`, `giveMeALocation()`, `giveMeATarget()`, `giveMeAnEquipment()`). Im Core werden heute `giveMeAnOptic()`, `giveMeATarget()` und `giveMeAnEquipment()` nur so, gebündelt, verwendet — kein Modul ruft eines der drei direkt auf. Zwei der fünf sind jedoch völlig eigenständig nützlich, für ein Modul, das nur dieses eine Stück Geräte-UI möchte, ohne die ganze Rolle zu übernehmen, die normalerweise damit einhergeht.

## `giveMeALocation()`: Beobachterkoordinaten, ohne ein `Navigator` zu sein

`defineMeAsNavigator()` zieht das automatisch mit ein, aber `Parkmanager` möchte dieselbe Property `location` (Breite/Länge/Höhe, verwendet zur Berechnung der Sonnenhöhe für den eigenen Zeitplan), ohne sich überhaupt als Navigator zu deklarieren:

```cpp
// src/modules/parkmanager/parkmanager.cpp
Parkmanager::Parkmanager(...)
    : IndiModule(...)
{
    loadOstPropertiesFromFile(":parkmanager.json");
    giveMeAnActions();
    giveMeALocation();
    ...
```

## `giveMeAnImage()`: eine Vorschau, ohne die volle Imager-Rolle

`defineMeAsImager()` zieht das ebenfalls mit ein, zusammen mit Optik und Geräteregistrierung — `Stacker` möchte nur das Paar `image`/`imgparms` (Vorschau, siehe [Ein Bild aufnehmen]({{% relref "../indi-modules/capture.de.md" %}})) für seinen eigenen akkumulierten Stack, völlig unabhängig von einem einzelnen Capture-Gerät:

```cpp
// src/modules/stacker/stacker.cpp
// Adds "imgparms" (stretch/jpegquality) and reuses the "image"
// property already defined in stacker.json - same shared definition
// every other imager module gets through defineMeAsImager().
// Preview-only (see onStackSaved()): the saved FITS stays the
// canonical linear accumulation regardless of this setting.
giveMeAnImage();
```

{{% notice style="info" title="createDeviceProperty()" %}}
`IndiModule` deklariert außerdem ein niedrigeres `createDeviceProperty()`, das offenbar dazu gedacht ist, einem Modul die Registrierung einer eigenen Geräteauswahl-Property außerhalb der obigen Menge `giveMeADevice()`/`giveMeAn...()` zu erlauben. Es wird im aktuellen Core nirgends aufgerufen — hier gibt es nichts zu zeigen, und keine Aussage darüber, wie gut es in der Praxis funktioniert.
{{% /notice %}}
