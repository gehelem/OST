---
title: Master/slave relationship
weight: 110
description: "One module commanding another: declareFamily, otherModuleSetValue, onOtherModuleEvent"
---

Example modules: [`hellomaster`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/hellomaster) (the master) and [`helloslave`](https://gitlab.ostserver.fr/ost/ostmodules/-/tree/main/src/modules/examples/helloslave) (the slave).

A module can command another one, chosen by instance (its name, not its class). This mechanism requires no INDI hardware at all — which is why it's covered here rather than in the next chapter.

## On the slave side: declaring itself available

```cpp
HelloSlave::HelloSlave(...)
    : Basemodule(...)
{
    giveMeAState();                       // "signals" property: state + description
    setStateEvent(OST::Idle, "idle", "", "");
    declareFamily("hello");               // arbitrary family name for this pair
}
```

- **`giveMeAState()`** creates, on demand (like all `giveMeA*()` helpers), the `signals` property (state + description) — nothing automatic, a bare `Basemodule` doesn't have this property by default.
- **`setStateEvent(state, description, event, event-description, ...)`** updates it all at once.
- **`declareFamily(name)`** registers the module in a family — which automatically feeds a controller list of values `loadedFamilies-<name>`, which any master can reference to let the user choose an instance. No connection to INDI: `declareFamily()` lives on `Basemodule` itself.

```cpp
void HelloSlave::onExternalEvent(OST::ExtEvent event)
{
    if (event.eltkey == "dowork")
    {
        setStateEvent(OST::Busy, "working", "dowork", "");
        getEltBool("actions", "dowork")->setValue(false, true);
        // ... travail réel ...
        setStateEvent(OST::Ok, "ready", "dowork", "");
    }
}
```

## On the master side: choosing an instance and commanding it

```json
"slaves": {
  "permission": 2,
  "hasprofile": true,
  "e": {
    "slavemodule": {
      "type": "string",
      "directedit": true, "autoupdate": true,
      "value": "helloslave",
      "listOfValues": "loadedFamilies-hello",
      "listOfValuesIsExternal": true
    }
  }
}
```

{{% notice style="warning" title="Good practice: the slaves property is hasprofile:true" %}}
Which slave to command is a user choice that must survive restarts — a master that forgot it would have to ask for its slave again on every module reload.
{{% /notice %}}

```cpp
otherModuleSetValue(getString("slaves", "slavemodule"), "actions", "dowork", true);
```

`otherModuleSetValue(instance, property, element, value)` sends it, by instance name.

## Observing what the slave reports

```cpp
void HelloMaster::onOtherModuleEvent(OST::EvType ev, QString mod, QString prp, QString elt, QVariant data, int line)
{
    if (mod != getString("slaves", "slavemodule")) return;
    if (ev != OST::EvType::ea || prp != "signals") return;

    QJsonObject o = data.toJsonValue().toObject()["e"].toObject();
    getEltLight("fromslave", "state")->setValue(OST::IntToState(o["state"].toInt()), true);
    getEltString("fromslave", "description")->setValue(o["statedescription"].toString());
}
```

{{% notice style="info" title="An event broadcast to everyone, filtered by each" %}}
The controller broadcasts the event of **any** module to **all** loaded modules — there is no explicit subscription to set up. It's up to `onOtherModuleEvent()` to filter itself on `mod` (the name of the instance it cares about), as above.
{{% /notice %}}
