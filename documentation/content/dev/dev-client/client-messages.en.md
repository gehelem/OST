---
title: Client → Server Messages
weight: 50
description: "All JSON messages that clients can send to the OST server"
---

## Message format

Every message is a JSON object with **one top-level key** identifying the command. The value is an object whose structure depends on the command.

All client command keys are **UPPERCASE** (e.g. `DU`, `SV`, `SA`, `GC`).

---

## Command index

| Key | Description |
|---|---|
| [`DU`](#du) | Request full dump |
| [`XX`](#xx) | Heartbeat / keepalive |
| [`LO`](#lo) | Login |
| [`IL`](#il) | Set language |
| [`SV`](#sv) | Set single element value |
| [`SA`](#sa) | Set all element values |
| [`DP`](#dp) | Request property dump |
| [`I1`](#i1) | Click property preicon1 |
| [`I2`](#i2) | Click property preicon2 |
| [`I3`](#i3) | Click property posticon1 |
| [`I4`](#i4) | Click property posticon2 |
| [`J1`](#j1) | Click element preicon |
| [`J2`](#j2) | Click element posticon |
| [`PL`](#pl) | Load profile |
| [`PS`](#ps) | Save profile |
| [`GC`](#gc) | Create grid line |
| [`GU`](#gu) | Update grid line |
| [`GD`](#gd) | Delete grid line |
| [`GF`](#gf) | Fetch/select grid line |
| [`GH`](#gh) | Move grid line up |
| [`GB`](#gb) | Move grid line down |
| [`GR`](#gr) | Reset (clear) grid |
| [`CL`](#cl) | Load a module configuration |
| [`CS`](#cs) | Save the current configuration |
| [`CD`](#cd) | Delete a saved configuration |
| [`CE`](#ce) | Create an empty saved configuration |
| [`CA`](#ca) | Add/update one module entry of a saved configuration |
| [`CK`](#ck) | Remove one module entry of a saved configuration |
| [`CU`](#cu) | Update a saved configuration's equipment/optics setup |
| [`FS`](#fs) | Select the watched file folder |
| [`FA`](#fa) | Toggle a webroot item in/out of the export selection |
| [`FC`](#fc) | Clear the export selection |
| [`FZ`](#fz) | Zip the current export selection, as a new job |
| [`ML`](#ml) | Load module |
| [`MK`](#mk) | Kill (unload) module |
| [`MR`](#mr) | Rescan the installed module libraries |
| [`LP`](#lp) | Purge logged messages from one or more emitters |
| [`QY`](#qy) | Query a module (inter-module mechanism, not client-facing) |
| [`YA`](#indi) | Start embedded INDI server |
| [`YZ`](#indi) | Stop embedded INDI server |
| [`YL`](#indi) | Load INDI driver |
| [`YR`](#indi) | Reload INDI driver |
| [`YS`](#indi) | Stop INDI driver |
| [`YC`](#indi) | Connect an INDI driver's device |
| [`YD`](#indi) | Disconnect an INDI driver's device |
| [`YT`](#indi) | Kill a raw OS-level INDI process (diagnostic) |
| [`YX`](#indi) | Scan connected USB hardware and start matching drivers |
| [`YQ`](#indi) | List connected USB-serial devices for manual pairing |
| [`YW`](#indi) | Confirm a USB-serial device's driver |
| [`YV`](#indi) | Remove a USB-serial device's pairing |
| [`YE`](#indi) | Start an equipment rig (drivers and devices) |
| [`YF`](#indi) | Stop an equipment rig |

---

All messages that target a module or property use the wrapper:

```json
{
  "COMMAND": {
    "m": {
      "ModuleName": {
        "p": {
          "propertyName": { ... }
        }
      }
    }
  }
}
```

where `m` stands for *modules* and `p` stands for *properties*.

---

## Session management

### `DU` — Request full dump {#du}

Must be sent immediately after connecting. The server replies with a `d` message containing all modules.

```json
{ "DU": { "language": "en" } }
```

| Field | Description |
|---|---|
| `language` | Preferred language for translated labels (`"en"`, `"fr"`, etc.) |

---

### `XX` — Heartbeat {#xx}

Send every 30 seconds to keep the connection alive. The server replies with `xx`.

```json
{ "XX": {} }
```

---

### `LO` — Login {#lo}

Required when the server has access control enabled (`grant-client` is `"-1"` in the dump response).

```json
{
  "LO": {
    "user": "username",
    "pw": "password",
    "language": "en"
  }
}
```

---

### `IL` — Set language {#il}

Changes the language for translated labels without re-connecting.

```json
{ "IL": { "language": "fr" } }
```

---

## Property value updates

### `SV` — Set single element value {#sv}

Use when `directedit` is `true` on the element — sends only one element's value immediately. On a `directedit: false` element the backend rejects it (error in the module log, nothing applied): use `SA` instead.

```json
{
  "SV": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {
            "e": {
              "iterations": 7
            }
          }
        }
      }
    }
  }
}
```

`e` contains a single `elementName: value` pair.

---

### `SA` — Set all element values {#sa}

Use to submit all editable elements of a property at once (e.g. from a form). Also used when `directedit` is `false`.

```json
{
  "SA": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {
            "e": {
              "iterations": 7,
              "exposure": 3.5,
              "active": true
            }
          }
        }
      }
    }
  }
}
```

{{% notice style="warning" title="Always send every element" %}}
An `SA` must include every editable element of the property. If any is missing, the backend applies nothing at all — not even the elements that were present — and logs a warning server-side (visible to the client via an `l` message). This is not a runtime condition to handle gracefully: it signals a bug in the client, which must always submit the complete set of elements.
{{% /notice %}}

---

### `DP` — Request property dump {#dp}

Asks the server to resend the full state of one property, as if it had just been (re)loaded — useful to force-refresh a property a client suspects is out of sync, without reloading the whole module. The server replies with an [`ap`]({{% relref "server-messages.en.md" %}}#ap) message for that property alone.

```json
{
  "DP": {
    "m": {
      "Focus": {
        "p": {
          "parameters": {}
        }
      }
    }
  }
}
```

No `e` field: `DP` targets the whole property, not a specific element.

---

## Icon actions {#icon-actions}

`preicon1`/`preicon2`/`posticon1`/`posticon2` (properties) and `preicon`/`posticon` (elements, see [Data model]({{% relref "structure.en.md" %}})) are not decorations: each is a **clickable action**. A non-empty value is the Google Fonts (Material Icons) icon name to render for it; clicking the rendered icon sends the matching command below with **no value or parameter at all** — an empty payload that simply targets the property (or element). What the action actually does server-side (saving a profile, loading a profile, starting a process...) is entirely up to the module; the client's only job is to render the icon and forward the click as-is.

An **empty string means there is no icon in that slot** — nothing to render, and consequently nothing to click or send. Don't render a placeholder or wire up a click handler for an empty icon field.

### `I1` — Click property preicon1 {#i1}

```json
{
  "I1": {
    "m": {
      "Focus": {
        "p": {
          "saveprofile": {}
        }
      }
    }
  }
}
```

### `I2` — Click property preicon2 {#i2}

```json
{
  "I2": {
    "m": {
      "Focus": {
        "p": {
          "loadprofile": {}
        }
      }
    }
  }
}
```

### `I3` — Click property posticon1 {#i3}

Same structure as `I1` / `I2`.

### `I4` — Click property posticon2 {#i4}

Same structure as `I1` / `I2`.

---

### `J1` — Click element preicon {#j1}

```json
{
  "J1": {
    "m": {
      "Focus": {
        "p": {
          "devices": {
            "e": {
              "myDevice": {}
            }
          }
        }
      }
    }
  }
}
```

### `J2` — Click element posticon {#j2}

Same structure as `J1`.

---

## Profile management

### `PL` — Load profile {#pl}

```json
{
  "PL": {
    "m": {
      "Focus": {
        "profile": "myProfile"
      }
    }
  }
}
```

The server replies with an `fl` (profile loaded) message and then sends updated property values.

{{% notice style="note" title="A transient `fc` precedes `fl`" %}}
The server sends an [`fc`]({{% relref "server-messages.en.md" %}}#fs) (unsaved changes) message immediately before `fl`, as an intermediate step of loading the profile, before the property's values actually change. A client that reacts to `fc` by showing an "unsaved changes" indicator will see it flash on for one message and self-correct once `fl` arrives right after — expected, not a bug.
{{% /notice %}}

---

### `PS` — Save profile {#ps}

```json
{
  "PS": {
    "m": {
      "Focus": {
        "profile": "myProfile"
      }
    }
  }
}
```

The server replies with an `fs` (profile saved) message.

---

## Grid operations

Grid commands target a specific property within a module. All use the `m` / `p` wrapper.

### `GC` — Create grid line {#gc}

Adds a new row to the grid with the provided element values.

```json
{
  "GC": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "e": {
              "target": "M31",
              "exposure": 120,
              "count": 10
            }
          }
        }
      }
    }
  }
}
```

The server replies with a `gc` message confirming the new row index.

{{% notice style="note" title="Just apply each `ea` as it arrives — nothing to reason about" %}}
Creating a grid line applies the submitted values to the property's base elements first, then appends the row and emits `gc`. This can take more than one `ea` message (one per changed base element, sent one after another — submitting `target`/`exposure`/`count` as above produces three separate `ea` messages before the final `gc`), but a client never needs to know or predict that: the server only ever sends exactly what's needed to keep the client's datastore correct, no more and no less (see [Client Architecture Principles]({{% relref "client-pattern.en.md" %}})). Apply each message exactly as it comes, the same way you always do, and the result is correct regardless of how many messages there were.

The one visible side effect: a property showing both its base elements and its grid at the same time (`showElts` and `showGrid` both true — an uncommon combination) will flicker through these intermediate states before the new row appears. This is the real datastore state, not a bug, and it resolves itself — no need to filter it out or poll to work around it.
{{% /notice %}}

---

### `GU` — Update grid line {#gu}

Updates a specific row (zero-based index `i`) with new element values.

```json
{
  "GU": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 1,
            "e": {
              "target": "M42",
              "exposure": 60
            }
          }
        }
      }
    }
  }
}
```

---

### `GD` — Delete grid line {#gd}

Removes the row at index `i` (zero-based).

```json
{
  "GD": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 0
          }
        }
      }
    }
  }
}
```

---

### `GF` — Fetch/select grid line {#gf}

Requests the server to load a grid row into the property's editable elements (used when clicking a row to edit it).

```json
{
  "GF": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 2
          }
        }
      }
    }
  }
}
```

---

### `GH` — Move grid line up {#gh}

Moves the row at index `i` up by one position.

```json
{
  "GH": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 3
          }
        }
      }
    }
  }
}
```

---

### `GB` — Move grid line down {#gb}

Moves the row at index `i` down by one position.

```json
{
  "GB": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {
            "i": 2
          }
        }
      }
    }
  }
}
```

---

### `GR` — Reset grid {#gr}

Clears the entire grid of a property (all rows removed) — not a single row like `GD`. The server broadcasts [`gr`]({{% relref "server-messages.en.md" %}}#gr) in response.

```json
{
  "GR": {
    "m": {
      "Sequencer": {
        "p": {
          "sequence": {}
        }
      }
    }
  }
}
```

No `i` field: `GR` targets the whole grid, not one row.

---

## Module lifecycle

### `CL` — Load a configuration {#cl}

Loads all the modules of a saved configuration (list in `controllerdata.availableconfs`, see [Controller]({{% relref "controller.en.md" %}})), then starts its equipment rig's drivers the same way [`YE`](#indi) would (see [Configuration setups]({{% relref "controller.en.md" %}}#configuration-setups)) - a configuration with no equipment set starts no driver, and the server logs a warning instead.

```json
{ "CL": { "name": "modules" } }
```

---

### `CS` — Save the current configuration {#cs}

Saves the set of currently loaded modules under the given name (`GlobalDatastore` is never included).

```json
{ "CS": { "name": "modules" } }
```

`setup` (optional) is the setup of the configuration: an `equipments` row and two `optics` rows, by name. It is saved when `equipment` is not empty; without it, the saved setup is kept. See [Configuration setups]({{% relref "controller.en.md" %}}#configuration-setups).

```json
{ "CS": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `CD` — Delete a saved configuration {#cd}

Removes a saved configuration (and its setup, if any) from the server's database. Does not touch whatever is currently loaded/running - only the saved record disappears. If the deleted configuration was `controllerdata.currentconf`, that field is cleared (set to an empty string).

```json
{ "CD": { "name": "modules" } }
```

---

### `CE` — Create an empty configuration {#ce}

Creates a new saved configuration with no modules - unlike `CS`, which always saves whatever is currently loaded, this writes a blank record directly, so a configuration can be built up afterward with `CA` without disturbing whatever is currently running. Refused (with a server log error) if a configuration of that name already exists.

`setup`, same shape as `CS`'s own `setup`, is required: a configuration with no modules only exists through its `equipment`/`optic`/`guideoptic` setup record, so a non-empty `setup.equipment` is mandatory - the request is refused otherwise.

```json
{ "CE": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `CA` — Add/update a configuration's module {#ca}

Adds or updates one module entry (`label`/`type`/`profile`, same fields `ML`/`availableconfs` use) of a saved configuration directly, without loading it or touching whatever module instance is currently running under that same label elsewhere. `label` and `type` are required; `profile` may be empty.

```json
{ "CA": { "name": "Sim", "label": "guider", "type": "guider", "profile": "default" } }
```

---

### `CK` — Remove a configuration's module {#ck}

Removes one module entry (by `label`) from a saved configuration directly, same reasoning as `CA` above.

```json
{ "CK": { "name": "Sim", "label": "guider" } }
```

---

### `CU` — Update a configuration's setup {#cu}

Updates just the `equipment`/`optic`/`guideoptic` setup of a saved configuration (same shape as `CS`'s own `setup`), without touching its module list or the live session. `setup.equipment` is required - the request is refused otherwise, same rule as `CE`.

```json
{ "CU": { "name": "Sim", "setup": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" } } }
```

---

### `ML` — Load module {#ml}

Requests the server to dynamically load a module. These commands target the controller: the payload does **not** use the `m`/`p` envelope.

```json
{ "ML": { "lib": "focus", "label": "MyFocuser", "profile": "default" } }
```

| Field | Description |
|---|---|
| `lib` | Module library **without** the `libost` prefix (the server adds it): `focus` for `libostfocus`. Available libraries are the keys of `controllerdata.libraries` |
| `label` | Label of this instance; the **module name** is this label without spaces. If a module with that name is already loaded, the request is refused |
| `profile` | Profile name to load (optional) |

{{% notice style="warning" title="Don't pass a controllerdata.libraries key as-is" %}}
The keys of `controllerdata.libraries` are already prefixed (`libostfocus`, `libostdummy`...). The server prepends `libost` again unconditionally, so forwarding a key straight through double-prefixes it and fails:

```json
{ "ML": { "lib": "libostdummy", "label": "MyDummy" } }
```
```
Error loading library MyDummy - Cannot load library libostlibostdummy: cannot open shared object file: No such file or directory
```

Strip the `libost` prefix from the key first (same transform `profiles`' keying convention relies on, see [Controller data]({{% relref "controller.en.md" %}})):

```json
{ "ML": { "lib": "dummy", "label": "MyDummy" } }
```
{{% /notice %}}

---

### `MK` — Kill (unload) module {#mk}

Requests the server to unload a running module, identified by its name.

```json
{ "MK": { "name": "MyFocuser" } }
```

`GlobalDatastore` cannot be unloaded: the request is refused (error message in the logs).

---

### `MR` — Rescan the installed module libraries {#mr}

Requests the server to read again the description of every installed module library, then to publish `controllerdata.libraries` anew. No payload.

```json
{ "MR": {} }
```

At startup the server reads each library's description only once: it is kept in its database (table `MODULELIBS`), and read again only for a library that is new, has changed (size, modification time), or after a server upgrade; a library that is gone is forgotten. `MR` reads them all again, whatever the database says — for a module library installed or replaced while the server runs, for instance. Modules already loaded are not affected.

---

## Module query

### `QY` — Query a module {#qy}

{{% notice style="warning" title="Inter-module communication, not a client feature" %}}
`QY`/`qa` exists primarily so one module can ask another module a question internally (a module calling `Basemodule::otherModuleQuery()`, which goes through this same mechanism). A client can technically send `QY` too — the envelope is identical — but there is no established client-facing use case for it today. It's documented here for completeness, and because it will matter when documenting how to build a module, not as something a client should build a feature around.
{{% /notice %}}

Generic, per-module request/answer mechanism: ask a module a named question with parameters, get a named answer back via [`qa`]({{% relref "server-messages.en.md" %}}#qa). Which query names a module actually understands (if any) is entirely up to that module — the protocol only defines the envelope. Note the payload has no `p` wrapper: `QY` targets the module itself, not one of its properties.

```json
{
  "QY": {
    "m": {
      "Sequencer": {
        "query": "profileduration",
        "params": { "profile": "default" }
      }
    }
  }
}
```

{{% notice style="note" title="Not much to see yet" %}}
Today only the `Sequencer` module implements a real answer (`profileduration`), used internally by the Planner module. No other shipped module responds meaningfully to any query name yet.
{{% /notice %}}

---

## File system

### `FS` — Select the watched folder {#fs}

Selects the folder whose file list the server publishes (see [File system]({{% relref "controller.en.md" %}}#fichiers)). The path is **relative to the webroot**; the empty string designates the root.

```json
{ "FS": { "folder": "/Sequencer/gam Cyg/LIGHT/Luminance" } }
```

The change is **server-wide** (all clients see the new list). The path is not validated: a non-existent folder yields an empty list.

### `FA` — Toggle an item of the export selection {#fa}

Adds or removes one webroot path (file or folder, same convention as `folders`/`files`) from the server-wide export selection (see [File export]({{% relref "controller.en.md" %}}#file-export)).

```json
{ "FA": { "item": "/Sequencer/gam Cyg/LIGHT/Luminance", "selected": true } }
```

### `FC` — Clear the export selection {#fc}

```json
{ "FC": {} }
```

### `FZ` — Zip the export selection {#fz}

Snapshots the current selection and starts a new zip job. The selection itself is left untouched, so another `FZ` can be sent right away for a second, independent job from the same (or a since-adjusted) selection.

```json
{ "FZ": {} }
```

---

## Logs

### `LP` — Purge logged messages {#lp}

Removes every history entry logged by one or more emitters - a module, but also a non-module context such as `CT` (Controller) or `GlobalDatastore` itself. The server answers by sending every connected client its own, freshly re-translated [`lr`]({{% relref "server-messages.en.md" %}}#lr) message with the full remaining history - clients replace their own log list wholesale rather than removing entries themselves.

```json
{ "LP": { "sources": ["Focus", "CT"] } }
```

| Field | Description |
|---|---|
| `sources` | Array of emitter names (the same strings seen in a log entry's own `c` field) whose messages should be removed |

---

## Embedded INDI server control {#indi}

`YA` through `YD`, plus `YX`, `YQ`, `YW` and `YV`, are only available when the server has an embedded INDI instance. `YT` is the odd one out — see below.

| Command | Description |
|---|---|
| `YA` | Start the embedded INDI server |
| `YZ` | Stop the embedded INDI server |
| `YL` | Load an INDI driver (`{"YL": {"driver": "<binary>"}}`) |
| `YR` | Reload an INDI driver (`{"YR": {"driver": "<binary>"}}`) |
| `YS` | Stop an INDI driver (`{"YS": {"driver": "<binary>"}}`) |
| `YC` | Connect an INDI driver's device (`{"YC": {"driver": "<binary>"}}`) |
| `YD` | Disconnect an INDI driver's device (`{"YD": {"driver": "<binary>"}}`) |
| `YT` | Kill a raw OS-level `indiserver`/`indi_*` process by PID (`{"YT": {"pid": <pid>}}`) |
| `YX` | Scan connected USB hardware and start every driver that matches a known device (`{"YX": {}}`) |
| `YQ` | List USB-serial devices currently connected, for manual pairing (`{"YQ": {}}`) |
| `YW` | Confirm a USB-serial device's driver (`{"YW": {"key": "<pairingKey>", "port": "<devnode>", "binary": "<binary>"}}`) |
| `YV` | Remove a USB-serial device's pairing (`{"YV": {"key": "<pairingKey>"}}`) |
| `YE` | Start the drivers of an equipment rig and connect its devices (`{"YE": {"name": "<equipment name>"}}`) |
| `YF` | Stop the drivers of an equipment rig (`{"YF": {"name": "<equipment name>"}}`) |

`YA` and `YZ` have no payload (`{"YA": {}}`). For `YL`, `YR`, `YS`, `YC` and `YD`, `driver` is the `binary` field of an entry of `controllerdata.indidrivers`. For `YT`, `pid` is the `pid` field of an entry of `controllerdata.systemwatcher.indiosprocesses`.

`YX`, `YQ`, `YW` and `YV` are the hardware auto-detect commands — see [Hardware auto-detect]({{% relref "controller.en.md" %}}#hardware-auto-detect) for the full picture. In short: `YX` has no payload and starts whichever driver matches the USB hardware it finds, exactly as `YL` would. `YQ` (no payload either) lists USB-serial devices on `controllerdata.serialdevices`, since a generic adapter cannot be identified from its vendor/product id alone. `YW` records a device's driver: `key` and `port` come from the matching `controllerdata.serialdevices` entry's `pairingKey` and `devnode`, `binary` is picked the same way as for `YL`. `YV` undoes a `YW` pairing by `key` alone - it only forgets the record, a driver already started for that device keeps running (`YS` stops it separately, if wanted).

`YE` and `YF` take the `name` of a row of the GlobalDatastore `equipments` grid. `YE` starts the embedded INDI server if needed, starts every driver of the rig one after the other and connects its devices. `YF` stops these drivers. The started rig is in `controllerdata.activeequipment` — see [Equipment rigs]({{% relref "controller.en.md" %}}#equipment-rigs).

{{% notice style="tip" title="YW also sets the device's port before it connects" %}}
Once the driver started through `YW` registers its device, the server sets its `DEVICE_PORT` INDI property to the paired port before any auto-connect happens — nothing for a client to do here, this is entirely server-side.
{{% /notice %}}

{{% notice style="tip" title="Loading a driver also connects its device" %}}
`YL` starts the driver's process. When its device registers on the bus, the server connects it on its own (INDI `CONNECTION.CONNECT`), then asks it to load its saved config. `YC`/`YD` stay available to connect or disconnect by hand. Like `YA`/`YZ`, `YC`/`YD` have no dedicated acknowledgment of their own (see the warning above): read `controllerdata.indiactivedrivers[].connection` (`connected`, `connecting`, `disconnected`, `error`, `unknown`) to know whether each device is connected, and `controllerdata.indidriverstatus` for the driver process.
{{% /notice %}}

{{% notice style="warning" title="YT works even when controllerdata.indiserver is N" %}}
Unlike every other command in this table, `YT` does not depend on the server managing its own embedded INDI instance — it operates directly on an OS process by PID, not on the server's driver bookkeeping. This is deliberate: it is a diagnostic/repair tool meant to clean up a rogue `indiserver`/`indi_*` process regardless of how it got there, including one the server never started itself. The server never trusts the PID blindly: it re-reads `/proc/<pid>/cmdline` itself and refuses to kill anything whose binary isn't `indiserver` or doesn't start with `indi_`, independently of whatever label the client sent along.
{{% /notice %}}

---

## Access control summary

| Server grant | Allowed commands |
|---|---|
| `grant-client: "1"` | All commands |
| `grant-client: "0"` | `DU`, `LO`, `IL` only |
| `grant-client: "-1"` | `LO` only (login required) |

Commands sent without sufficient grant are silently rejected by the server.
