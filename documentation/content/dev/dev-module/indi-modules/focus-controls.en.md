---
title: Ready-made manual controls
weight: 60
description: "giveMeAFocuser(): mirroring a device's own raw INDI control properties as a ready-made panel, with no code to write"
---

Example module: [`hellofocuscontrols`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellofocuscontrols).

{{% notice style="warning" title="Not to be confused with defineMeAsFocuser()" %}}
Despite the similar name, this has nothing to do with [Ready-made families]({{% relref "families.en.md" %}})'s `defineMeAsFocuser()`. That one declares the OST-level "focus" family/role (`parms`/`signals`/`actions`, usable as a master/slave or sequencer target). `giveMeAFocuser()` here is a completely different, unrelated mechanism: a generic mirror of the focuser's own **raw INDI control properties**, for a manual control panel. A module can use either, both, or neither — nothing about one requires or implies the other.
{{% /notice %}}

## One call, a whole panel

```cpp
HelloFocusControls::HelloFocusControls(...)
    : IndiModule(...)
{
    giveMeAFocuser();
}
```

That line alone registers `devices`."focuser"` itself (`giveMeADevice()` under the hood, no separate call needed) and opts this module into mirroring a fixed list of focuser-related INDI properties — direction, absolute/relative position, max, sync, abort, reverse, backlash (toggle + steps), speed, timer — as they appear on the connected focuser. Nothing else to write: `IndiModule`'s own `newProperty()`/`updateProperty()` build and refresh the mirror generically, and `onExternalEventIndi()` (also already in `IndiModule`, ahead of the module's own `onExternalEvent()` in the [event chain]({{% relref "../basics/overview.en.md" %}})) forwards every write straight back to the device — no JSON declaration, no `onExternalEvent` code, for any of it.

`giveMeMountControls()` and `giveMeCameraControls()` follow the exact same principle for a mount and a camera, each with its own fixed property list — see `IndiModule`'s own header for the full three lists. `giveMeCameraControls()` is the one exception that does **not** register its own device: nearly every imager module already calls `giveMeADevice("camera", ...)` on its own, often under its own label.

{{% notice style="info" title="Writes bypass sendModNewSwitch()/Number() on purpose" %}}
The forwarding above talks to the device through the native `INDI::BaseClient` API (`dp.getSwitch()`/`getNumber()` + `sendNewSwitch()`/`sendNewNumber()`), not the `sendModNewSwitch()`/`sendModNewNumber()` helpers seen in [Acting on the device]({{% relref "device-actions.en.md" %}}): those hardcode their own exclusivity handling, which would clear every other element of a property such as `TELESCOPE_PARK` whenever one is turned off — exactly the kind of single-element "fetch, change one, send the whole vector back" shortcut that chapter's own warning cautions against for a property where several elements matter at once.
{{% /notice %}}

## Locking the panel during an automated routine

```cpp
void HelloFocusControls::onExternalEvent(OST::ExtEvent event)
{
    if (event.eltkey == "simulatebusy" && getBool(event.prpkey, event.eltkey))
    {
        disableFocusControls();
        // ... routine en cours ...
        enableFocusControls();
    }
}
```

`disableFocusControls()`/`enableFocusControls()` lock/unlock every mirrored focuser-control property read-only on the client side at once — a no-op before `giveMeAFocuser()` was ever called, or before any of these properties exist yet. The real core `Focus` module calls these around its own autofocus/loop sequences, for the same reason [Locking a property during a long-running operation]({{% relref "families.en.md" %}}) locks `parms`: a manual click on the panel above must not interfere with a routine already in flight. `giveMeMountControls()`/`giveMeCameraControls()` each have their own `disable`/`enable` pair, independent of this one.
