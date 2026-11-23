---
title: giveMeALocation/giveMeAnImage used on their own
weight: 60
description: "The building blocks defineMeAsXxx() bundles, called directly when a module wants only one of them"
---

[Ready-made families]({{% relref "../indi-modules/families.en.md" %}}) shows `defineMeAsImager()`/`defineMeAsNavigator()`/`defineMeAsPlanner()` each bundling several smaller `giveMeAn...()` building blocks at once (`giveMeAnOptic()`, `giveMeAnImage()`, `giveMeALocation()`, `giveMeATarget()`, `giveMeAnEquipment()`). In the core today, `giveMeAnOptic()`, `giveMeATarget()` and `giveMeAnEquipment()` are only ever used that way, bundled — no module calls any of the three directly. Two of the five, though, are useful entirely on their own, for a module that wants just that one piece of equipment-level UI without taking the whole role that normally comes with it.

## `giveMeALocation()`: observer coordinates, without being a `Navigator`

`defineMeAsNavigator()` pulls this in automatically, but `Parkmanager` wants the same `location` property (latitude/longitude/elevation, used to compute sun altitude for its own schedule) without declaring itself a navigator at all:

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

## `giveMeAnImage()`: a preview, without the full imager role

`defineMeAsImager()` pulls this in too, alongside optics and device registration — `Stacker` only wants the `image`/`imgparms` preview pair (see [Capturing an image]({{% relref "../indi-modules/capture.en.md" %}})) for its own accumulated stack, entirely independent of any single capture device:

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
`IndiModule` also declares a lower-level `createDeviceProperty()`, apparently meant to let a module register a custom device-selection property outside the `giveMeADevice()`/`giveMeAn...()` set above. It is not called anywhere in the current core — nothing here to show, and no claim about how well it works in practice.
{{% /notice %}}
