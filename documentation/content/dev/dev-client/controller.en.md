---
title: Controller, GlobalDatastore and files
weight: 30
description: "What is not an ordinary module: controller data, system load, configurations, the GlobalDatastore module, the file system"
---

This page describes what falls outside the "modules → properties → elements" scheme of the previous pages: the **controller data**, the central **`GlobalDatastore`** module and the server's **file system**. A client that only displays modules does not need them; a client that wants to offer what a global settings page provides (configurations, INDI drivers, server load, equipment, images) has to handle them.

## Controller data (`controllerdata`)

The controller is the server component that loads the modules and drives the embedded INDI server. It exposes its own data in the dump, under the `controllerdata` key (see [`d`]({{% relref "server-messages.en.md" %}}#d)), then keeps it up to date with [`uc`]({{% relref "server-messages.en.md" %}}#uc) messages.

| Key | Content |
|---|---|
| `availableconfs` | Saved module configurations: object `configuration name → list of {modulelabel, moduletype, profilename}` |
| `currentconf` | Name of the current configuration |
| `banner` | Server banner (free text, `--banner` option) |
| `git` | Server version: `Gitdate`, `Githash`, `Gitmessage`, `Gittag` |
| `libraries` | Available module libraries, one metadata object per library — keys are **prefixed with `libost`** (`libostfocus`, `libostdummy`...); strip it before passing to [`ML`]({{% relref "client-messages.en.md" %}}#ml). Read again by [`MR`]({{% relref "client-messages.en.md" %}}#mr) |
| `profiles` | Available profiles: object `transformed library name → list of profile names` — see the keying convention below |
| `indiserver` | `"N"` if the embedded INDI server is disabled (`--indiserver`); otherwise `"U"` once it is confirmed running, `"D"` once it isn't (startup fails, crashes, or is stopped) |
| `indidrivers` | Catalogue of INDI drivers declared in the INDI XML files: list of `{binary, family, label, mdpd, manufacturer, version, installed}` — see [INDI server and drivers](#indi-server-and-drivers) |
| `indiactivedrivers` | Live INDI devices, one entry per device: list of `{binary, family, label, name, onBus, connection, interfaces, driverExec, driverVersion, message, messageTime}` |
| `indidriverstatus` | Health of each INDI driver process, one entry per driver binary — see [Driver status](#indi-driver-status) |
| `activeequipment` | Equipment rig started with `YE`: `{name, drivers, devices, unresolved, startedAt}` — see [Equipment rigs](#equipment-rigs) |
| `configurationsetups` | Saved configuration setups: object `configuration name → {equipment, optic, guideoptic}` — see [Configuration setups](#configuration-setups) |
| `serialdevices` | USB-serial devices currently connected, for manual driver pairing — see [Hardware auto-detect](#hardware-auto-detect) below |
| `systemwatcher` | Server load, see below |
| `files`, `folders` | Copy of `d.files.files` and `d.files.folders`, see [File system](#fichiers) |
| `selecteditems` | Webroot paths currently picked for export, see [File export](#file-export) |
| `zipjobs` | Export jobs (running and finished), see [File export](#file-export) |

{{% notice style="warning" title="`profiles` keying: not the library name as-is, not `infos.template`" %}}
`profiles` is keyed by the module's **library name** (the same string passed as `lib` to [`ML`]({{% relref "client-messages.en.md" %}}#ml), i.e. the key in `controllerdata.libraries` with the `libost` prefix stripped) — but transformed: **first letter uppercased, the rest lowercased** (`"focus"` → `"Focus"`, not a simple capitalize — a library name containing another uppercase letter would still be flattened, e.g. a hypothetical `"myFocus"` → `"Myfocus"`). This key is neither the module's instance name/label, nor necessarily identical to `infos.template` (they usually match in practice, but the two are set independently and nothing in the protocol guarantees it).

This convention is undocumented anywhere else and isn't enforced by the backend — it was reverse-engineered from Rooster's own lookup logic. Two independent clients built from this documentation alone got tripped up by it (a profile picker silently rendering empty). If you need to look up a module's available profiles, replicate this exact transform on the library name rather than guessing.
{{% /notice %}}

{{% notice style="warning" title="`uc`: one key per message, value replaced as a whole" %}}
A `uc` message carries **a single key** of `controllerdata`, and its value **entirely replaces** the old one (no merge). A client that only reads the first key of the payload (as Rooster does) is therefore correct as long as the server sends only one key per message, which is the case today.
{{% /notice %}}

### `systemwatcher`: server load {#systemwatcher-server-load}

The server measures its own load at regular intervals and broadcasts it to all clients. The interval is set with the `--systemwatchinterval` option (seconds, **10 by default** when absent; it can no longer be disabled - `0` or an invalid value falls back to 30s instead). The message is an ordinary `uc`, and the latest value is also present in `controllerdata.systemwatcher` of the dump.

```json
{
  "uc-update controller data": {
    "systemwatcher": {
      "cpu": { "load_1m": 10.42, "load_5m": 9.79, "load_15m": 4.51 },
      "ram": { "used_mb": 12194, "total_mb": 31941 },
      "disks": [
        { "device": "/dev/nvme0n1p2", "mountpoint": "/", "used_gb": 789.4, "total_gb": 915.3 }
      ],
      "network": [
        { "iface": "enp4s0", "rx_kbps": 16.27, "tx_kbps": 448.8 }
      ],
      "temperatures": [
        { "type": "Tctl", "temp_c": 75.375 }
      ],
      "indiosprocesses": [
        { "pid": 4821, "ppid": 1, "binary": "indiserver" },
        { "pid": 4830, "ppid": 4821, "binary": "indi_asi_ccd" }
      ]
    }
  }
}
```

| Field | Meaning |
|---|---|
| `cpu.load_1m` / `load_5m` / `load_15m` | System **load average** (as in `/proc/loadavg`), **not a utilisation percentage**: 1.0 = one core saturated on average |
| `ram.used_mb` / `total_mb` | Used memory (total − available) and total memory, in MB |
| `disks[]` | One entry per mounted storage device (`/dev/*`, excluding `loop`): `device`, `mountpoint`, `used_gb`, `total_gb` |
| `network[]` | One entry per interface (excluding `lo`): `rx_kbps` / `tx_kbps` rates measured between two messages; the first measurement of an interface is 0 |
| `temperatures[]` | Processor hardware sensors: `type`, `temp_c`. **The list can be empty** depending on the machine (only Intel `coretemp` and AMD `k10temp` sensors are read) |
| `indiosprocesses[]` | Raw OS-level inventory of every `indiserver`/`indi_*` process actually running (`pid`, `ppid`, `binary`), orphaned or duplicated ones included — diagnostic taskmanager, see [INDI server and drivers](#indi-server-and-drivers) below |

{{% notice style="tip" title="Don't assume the arrays are filled" %}}
`disks`, `network` and especially `temperatures` can be empty. A client should hide the corresponding section rather than display an empty array. The protocol does not provide the server's number of cores: a CPU gauge therefore cannot be a real percentage, the value has to be shown as a load.
{{% /notice %}}

## Configurations and module lifecycle

A **configuration** is a named set of modules (library, label, profile) that the server can reload in one go. The list is in `controllerdata.availableconfs`, the active configuration in `controllerdata.currentconf`.

| Action | Command | Detail |
|---|---|---|
| Load a configuration | [`CL`]({{% relref "client-messages.en.md" %}}#cl) | Loads all the modules of the configuration |
| Save the current configuration | [`CS`]({{% relref "client-messages.en.md" %}}#cs) | Under the given name |
| Delete a saved configuration | [`CD`]({{% relref "client-messages.en.md" %}}#cd) | By name - does not touch what is currently loaded |
| Create an empty saved configuration | [`CE`]({{% relref "client-messages.en.md" %}}#ce) | Required setup - no modules, unlike `CS` |
| Add/update a module of a saved configuration | [`CA`]({{% relref "client-messages.en.md" %}}#ca) | Edits the saved record directly, not the live session |
| Remove a module of a saved configuration | [`CK`]({{% relref "client-messages.en.md" %}}#ck) | By label - same, edits the saved record directly |
| Update a saved configuration's setup | [`CU`]({{% relref "client-messages.en.md" %}}#cu) | Equipment/optics only, not the module list |
| Load a module | [`ML`]({{% relref "client-messages.en.md" %}}#ml) | Library, label, optional profile |
| Unload a module | [`MK`]({{% relref "client-messages.en.md" %}}#mk) | By module name |

The modules actually loaded are those of the dump (`d.m`); they appear and disappear through [`aa`]({{% relref "server-messages.en.md" %}}#aa) and [`dm`]({{% relref "server-messages.en.md" %}}#dm). A configuration **never** contains `GlobalDatastore` (see below), which is always present.

{{% notice style="note" title="A configuration starts its equipment rig, not a frozen driver list" %}}
`CL` starts whatever INDI drivers the configuration's own equipment rig needs, the same way [`YE`]({{% relref "client-messages.en.md" %}}#indi) would — see [Configuration setups](#configuration-setups). There is no separate, frozen snapshot of drivers to keep in sync with the module list.
{{% /notice %}}

{{% notice style="note" title="Removing a saved configuration" %}}
[`CD`]({{% relref "client-messages.en.md" %}}#cd) removes a saved configuration (and its setup, if any) from the database — it does not touch whatever is currently loaded/running, only the saved record disappears. A configuration a client no longer wants would otherwise stay in `controllerdata.availableconfs` indefinitely (before `CD`, it could only be overwritten under the same name by another `CS`).
{{% /notice %}}

{{% notice style="note" title="Editing a saved configuration without loading it" %}}
[`CE`]({{% relref "client-messages.en.md" %}}#ce), [`CA`]({{% relref "client-messages.en.md" %}}#ca), [`CK`]({{% relref "client-messages.en.md" %}}#ck) and [`CU`]({{% relref "client-messages.en.md" %}}#cu) build or edit a saved configuration's module list or setup directly in the database, independently of `controllerdata.currentconf` and of whatever modules happen to be loaded right now. `CS`/`CL` stay the only commands that touch the live session - these four never start, kill or reconfigure a running module, they only change what `CL` would load later.
{{% /notice %}}

### Configuration setups (`configurationsetups`) {#configuration-setups}

A configuration can have one setup: the equipment rig (a row of the GlobalDatastore `equipments` grid), the main optic and the guide optic (rows of the `optics` grid) it is used with, by name. The server keeps it in the `CONFIGURATIONSETUPS` table, keyed by configuration name. A rig holds no optic, because the same rig is used with several tubes: the pairing belongs to the configuration.

`CS` saves the setup when its optional `setup` field has a non-empty `equipment`; without it, the saved setup of that name is kept. [`CU`]({{% relref "client-messages.en.md" %}}#cu) updates it on its own, without saving the live session's module list. `CD` deletes it. Configurations saved before have no setup.

```json
"configurationsetups": {
  "Sim": { "equipment": "Sim rig", "optic": "Newton 200", "guideoptic": "Guide 50" }
}
```

`CL` reads the configuration's own setup and starts its `equipment` rig the same way [`YE`]({{% relref "client-messages.en.md" %}}#indi) would (see [Equipment rigs](#equipment-rigs)) — a configuration with no equipment set starts no driver at all, and the server logs a warning. The setup does not change the optic of the loaded modules: that part stays descriptive, for the web client setup wizard and the configurations panel to show.

### INDI server and drivers {#indi-server-and-drivers}

Unless `controllerdata.indiserver` is `"N"`, the server drives an embedded INDI instance. The [`YA`/`YZ`/`YL`/`YR`/`YS`]({{% relref "client-messages.en.md" %}}#indi) commands start it, stop it and manage the drivers; `controllerdata.indidrivers` gives the available catalogue and `controllerdata.indiactivedrivers` what is running. `binary` is the value to pass as `driver` in `YL`, `YR` and `YS`. `controllerdata.indidriverstatus` tells whether each driver process actually runs.

`controllerdata.indidrivers` is the catalogue, read from the INDI XML files. One entry per driver:

| Field (`indidrivers[]`) | Meaning |
|---|---|
| `label` | Catalogue name of the driver, for display |
| `binary` | Driver executable, the value to pass as `driver` in `YL`, `YR` and `YS` |
| `family` | INDI device group (`CCDs`, `Telescopes`, `Focusers`, `Filter Wheels`...); use it to group drivers by device type |
| `mdpd` | `true` if one process of this binary can register more than one device ("multiple devices per driver") |
| `manufacturer` | `manufacturer` attribute of the driver in the XML file, `""` if absent |
| `version` | Driver version declared in the XML file, `""` if absent |
| `installed` | `true` if the binary is found in `PATH` or in the directory of `indiserver`. An entry with `false` is declared in the XML but cannot be started |

`controllerdata.indiactivedrivers` has one entry per live device on the INDI bus:

| Field (`indiactivedrivers[]`) | Meaning |
|---|---|
| `name` | Live device name on the bus; falls back to `label` until the device registers. An mdpd binary can register several devices, so `name` and `label` can differ |
| `label` | Catalogue name of the driver that was started |
| `binary` | Driver executable. For a device OST did not start, filled from `driverExec` once known |
| `family` | INDI device group, from the catalogue entry of `binary` |
| `onBus` | `true` once the device is registered on the bus. `false` for the entry published when OST starts a driver: its `name` is then the catalogue label, which is often not the real device name. Do not pick or store a device name from an entry with `onBus: false` |
| `connection` | `connected`, `connecting`, `disconnected`, `error` or `unknown`, see the next table |
| `interfaces` | Device types reported by the driver. Decoded from the `DRIVER_INFO.DRIVER_INTERFACE` bitmask with a fixed name table, in bit order: `telescope`, `ccd`, `guider`, `focuser`, `filter`, `dome`, `gps`, `weather`, `ao`, `dustcap`, `lightbox`, `detector`, `rotator`, `spectrograph`, `correlator`, `aux`, `output`, `input`, `power`, `imu`, `pac`. Unknown bits are ignored. `[]` until known |
| `driverExec` | Executable that owns the device (`DRIVER_INFO.DRIVER_EXEC`), `""` until known |
| `driverVersion` | Driver version reported by the device (`DRIVER_INFO.DRIVER_VERSION`), `""` until known |
| `message` | Last message sent by the device, trimmed, about 200 characters max, `""` if none |
| `messageTime` | Time of `message`, ISO 8601 UTC, `""` if none |

`connection` comes from the device `CONNECTION` switch property:

| `connection` | `CONNECTION` property |
|---|---|
| `connected` | `CONNECT` is On, state Ok or Idle |
| `connecting` | State Busy |
| `error` | State Alert |
| `disconnected` | `CONNECT` is Off |
| `unknown` | Property not received yet |

An older server does not send the new fields. A client must accept entries without them and treat them as unknown.

{{% notice style="warning" title="YA/YZ/YL/YR/YS have no dedicated acknowledgment" %}}
None of these commands sends a confirmation message of its own. For drivers, read [`indidriverstatus`](#indi-driver-status): after `YL`/`YR` the driver goes to `starting`, then to `running` when its device registers, to `nodevice` if the process runs but finds no hardware, or to `exited` if the process stops. After `YS` the entry leaves the list once the process and its devices are gone. `indiactivedrivers[].connection` then tells whether each device is connected. `YA`/`YZ` produce no `uc` of their own, only `l` (log) messages meant for a human; read `controllerdata.indiserver` instead, which tracks the up/down state of the embedded server live (a crash included).
{{% /notice %}}

### Driver status (`indidriverstatus`) {#indi-driver-status}

`controllerdata.indidriverstatus` tells, for each driver binary, whether the driver process runs and found its hardware. The server builds it from three sources: the local OS processes (same scan as `indiosprocesses`), the drivers OST was asked to start, and the live devices of `indiactivedrivers`. A binary is listed when at least one of these is true: a local process runs it, OST started it (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`, see `requested`) and did not stop it since (`YS`, `YF`, `YZ`), or a live device belongs to it.

```json
"indidriverstatus": [
  {
    "binary": "indi_simulator_ccd",
    "label": "CCD Simulator",
    "family": "CCDs",
    "state": "running",
    "pids": [12345],
    "devices": ["CCD Simulator"],
    "requested": true,
    "startedAt": "2026-12-10T12:00:00Z"
  }
]
```

| Field (`indidriverstatus[]`) | Meaning |
|---|---|
| `binary` | Driver executable, the value to pass as `driver` in `YL`, `YR` and `YS` |
| `label` | First catalogue label for this binary, else the first device name, else `binary` |
| `family` | First catalogue family for this binary, `""` if not in the catalogue |
| `state` | Driver health, see the next table |
| `pids` | PIDs of the local OS processes running this binary; `[]` if none |
| `devices` | Names of all `indiactivedrivers` entries of this binary (`indiactivedrivers[].name`), on the bus or not yet. Can be non-empty in any state, for example `starting`, `nodevice` or `duplicate` |
| `requested` | `true` if OST was asked to start this driver (`YL`, `YR`, `CL`, `YX`, `YW`, `YE`) and received no `YS`/`YF`/`YZ` since. A `YL` on a driver that already runs also sets it |
| `startedAt` | Time of the start request, ISO 8601 UTC, `""` if not `requested`. A `YL` on a driver that already runs keeps the existing value |

The first rule that matches gives the state:

| `state` | Rule | Meaning |
|---|---|---|
| `duplicate` | More than one local process runs this binary | Duplicate processes; kill the extra ones with `YT` |
| `running` | At least one of its devices is registered on the bus | The driver is up and exposes its device(s) |
| `starting` | Requested less than 30 s ago, not `running` since this request, no device on the bus | Wait |
| `nodevice` | A local process runs, no device on the bus | The driver is up but found no hardware (unplugged, wrong port, permissions) |
| `exited` | Requested, no process, no device on the bus | The driver stopped without `YS` (crash, missing library, hardware error) |
| `nodevice` | Any other case: not requested, no process, a device listed in `indiactivedrivers` but not on the bus | Device known but not seen on the bus |

A device in `indiactivedrivers` that is not yet registered on the bus does not count for `running`. Once a requested driver reached `running`, it never goes back to `starting`, even inside its 30 s window: if its devices leave the bus, it goes to `nodevice` or `exited`. This is reset by `YS`, `YR`, `YZ`, or a start that really launches a new process. When a requested driver exits, its devices are removed from `indiactivedrivers`, so `devices` is `[]` for an `exited` entry.

The list is sorted by `family`, then `label`. The server recomputes it on every `systemwatcher` tick, when a device registers on the bus or leaves it, when the device list of `indiactivedrivers` changes (an update of `connection`, `interfaces`, `driverExec`, `driverVersion` or `message` alone does not trigger it), every 2 s while at least one driver is `requested`, when a driver is started, stopped or reloaded, when the INDI bus connection is lost and when the INDI server is stopped. It sends a `uc` only when the list differs from the last one sent.

When a requested driver goes to `exited`, the server logs a warning once. A client handles this state with the existing commands, no new command is needed:

- `YL` with this `binary` restarts the driver;
- `YS` with this `binary` dismisses the entry: it clears `requested`, and since no process and no device remain, the entry leaves the list.

Stopping the INDI server (`YZ`) clears every `requested` flag. Losing the INDI bus connection does not clear them.

An older server does not send this key. A client can then build one `running` entry per `binary` from `indiactivedrivers`.

### Equipment rigs (`activeequipment`) {#equipment-rigs}

An equipment rig is a group of rows of the GlobalDatastore `equipments` grid sharing the same `name`: one row per device, each with a `device` (an INDI device name, or a driver binary when `role` is `driver`) and a `role` (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, or `driver` for an extra driver binary not tied to any device). Two rows can share the same role - e.g. two cameras on the same rig, each on its own tube. A rig holds no optic: a configuration pairs a rig with its optics (see [Configuration setups](#configuration-setups)).

[`YE`]({{% relref "client-messages.en.md" %}}#indi) starts a rig by name. The server:

1. finds the driver binary of each row: for a `driver` row, its own `device` value already is the binary; for every other row, the binary of the live device, its `DRIVER_EXEC`, the binary this device used the last time it was live (the server keeps device name → binary in its database, from `DRIVER_EXEC`), the catalogue entry whose label matches the device name (same rule as for mdpd drivers), then the only catalogue binary of the role's device type whose manufacturer starts the device name (e.g. "ToupTek ATR2600C" → `indi_toupcam_ccd`, catalogue label "Toupcam");
2. starts the embedded INDI server if it does not run (not when `indiserver` is `"N"`);
3. starts the drivers. While an mdpd driver has not registered its device yet, the next mdpd drivers wait; the other drivers start right away;
4. connects each device of the rig when it registers, and connects the devices already on the bus that are not connected.

Only one rig is started at a time. On each `YE`, the drivers of the started rig that the new list does not need are released, also when the same rig is started again after its row changed. [`YF`]({{% relref "client-messages.en.md" %}}#indi) releases the drivers of a rig; for a rig that is not the started one, the drivers the started rig uses are kept. Releasing a driver stops it, or disconnects its devices when `indiserver` is `"N"`. `YZ` also clears the started rig.

A device name with no driver found (the device is not on the bus and its name matches no catalogue label, which happens with some mdpd drivers) is listed in `unresolved` and logged as a warning. Add its driver binary as its own row with role `driver` to fix it.

```json
"activeequipment": {
  "name": "Sim rig",
  "drivers": ["indi_simulator_ccd", "indi_simulator_telescope"],
  "devices": ["CCD Simulator", "Telescope Simulator"],
  "unresolved": [],
  "startedAt": "2026-12-10T12:00:00Z"
}
```

| Field (`activeequipment`) | Meaning |
|---|---|
| `name` | Name of the started rig, `""` when no rig is started |
| `drivers` | Driver binaries started for the rig |
| `devices` | Device names of the rig (each name once) |
| `unresolved` | Device names with no driver found |
| `startedAt` | Time of the `YE`, ISO 8601 UTC, `""` when no rig is started |

`YE` and `YF` send no acknowledgment of their own: read `activeequipment` for the rig, `indidriverstatus` for the drivers and `indiactivedrivers[].connection` for the devices. `CL` and `YX` use the same start queue: only mdpd drivers wait for each other, the others start right away. The setup wizard adds a `driver` row for the drivers of the devices picked in it (rotators, covers and other accessories included), so `YE` starts them even before their devices are on the bus.

{{% notice style="warning" title="Grid edits are kept only after a profile save" %}}
The `equipments`, `optics` and `locations` grids belong to the GlobalDatastore profile. `GC`, `GU` and `GD` only change the server memory. Send `PS` on GlobalDatastore (profile `default`) to keep the change after a restart. The web client rig panel and setup wizard send it after their own changes.
{{% /notice %}}

### Hardware auto-detect {#hardware-auto-detect}

Two complementary mechanisms, both reusing the same driver-start path as `YL`, let a client start INDI drivers for connected hardware without the user picking them one by one from the catalogue.

**Tier 1 — known USB hardware.** [`YX`]({{% relref "client-messages.en.md" %}}#indi) inspects the USB devices currently connected and matches each one's vendor/product id against the udev rules files already installed on the machine (the vendor's own SDK package, or indi-3rdparty/INDIGO's own packaging) — not a list the server maintains itself, so a new camera model or a new accessory id is picked up the moment that package is upgraded, no server update needed. A handful of vendors without a usable per-product rule (their own udev rule only ever grants permissions at the vendor level) fall back to a hardcoded default driver instead. Starting a candidate whose actual hardware is not present is harmless — nothing registers, and starting an already-running driver again is a no-op.

**Tier 2 — USB-serial devices.** A generic USB-serial adapter's vendor/product id says nothing about what is actually wired to it, so this half is a manual pairing done once per device: `controllerdata.serialdevices` (populated by [`YQ`]({{% relref "client-messages.en.md" %}}#indi), no payload) lists every `/dev/ttyUSB*`/`/dev/ttyACM*` currently connected, with a `knownBinary` field already filled in for anything paired before. For an unpaired entry, a client asks the user which driver it is and sends [`YW`]({{% relref "client-messages.en.md" %}}#indi) with that entry's `pairingKey` and `devnode`; the server starts the driver right away and remembers the pairing, keyed by the adapter's own USB serial number when it has one programmed, otherwise its physical port path — either way, not `/dev/ttyUSBx` itself, which is not guaranteed stable across reboots. A paired device is then resolved automatically on every later `YX`, exactly like tier 1 hardware. [`YV`]({{% relref "client-messages.en.md" %}}#indi) undoes a pairing by `key` alone, the same way [`CD`]({{% relref "client-messages.en.md" %}}#cd) removes a saved configuration: only the record goes away, a driver already started for that device is left running.

| Field (`serialdevices[]`) | Meaning |
|---|---|
| `devnode` | The device path (`/dev/ttyUSBx`, `/dev/ttyACMx`) |
| `pairingKey` | Stable identifier to send back as `YW`'s `key` |
| `vendorId` / `productId` | The adapter chip's own USB ids — identify the adapter, not what is wired to it |
| `manufacturer` / `product` | The adapter's own USB strings, for display |
| `knownBinary` | The driver this device was already paired to, empty if none yet |

{{% notice style="tip" title="YW also sets the device's port before it connects" %}}
Once the driver started through `YW` registers its device on the bus, the server sets its `DEVICE_PORT` INDI property to the paired port before any auto-connect happens — nothing for a client to do here, this is entirely server-side.
{{% /notice %}}

### Diagnostic taskmanager (`indiosprocesses` / `YT`)

`controllerdata.systemwatcher.indiosprocesses` (see [`systemwatcher`](#systemwatcher-server-load) above) is a flat OS-level inventory of every `indiserver`/`indi_*` process actually running, refreshed on every `systemwatcher` tick regardless of `controllerdata.indiserver`. It exists alongside `indiactivedrivers` rather than instead of it: `indiactivedrivers` is bus-level, one entry per distinct device **name**, so it cannot tell two duplicate OS processes exposing the same device apart — `indiosprocesses` can, since it lists raw `pid`/`ppid`/`binary` triples.

[`YT`]({{% relref "client-messages.en.md" %}}#indi) kills one of these processes by PID. It is deliberately available whatever `controllerdata.indiserver` is, and whether or not the killed process is the one the server itself started or reattached to — see the warning on `YT` in Client → Server Messages for the server-side PID re-verification. A kill needs no explicit resync: when a driver process dies, `indiserver` reports its devices as gone, and `indiactivedrivers` and `indidriverstatus` are updated from that. If the killed process was the server's own tracked `indiserver`, `controllerdata.indiserver` flips to `"D"` right away.

## The `GlobalDatastore` module {#globaldatastore}

`GlobalDatastore` is a module **like any other in the dump** (`d.m.GlobalDatastore`, with properties, elements, grids, profiles), but its role is central:

- it is created by the server **before all other modules** and is **always present**: `MK` on it is refused, and it is never included in a configuration;
- it holds the **shared equipment reference** that all the other modules consult: optics, locations, equipments (sets of devices) and INDI servers.

Its grids feed lists of values (LOVs) of the same name, present in `d.lovs` (`optics`, `locations`, `equipments`, `servers`) and rebuilt on every change of the grid - `equipments` from the `name` of each row, so it lists rig names even though several rows now share one. A static `equipmentroles` LOV, not tied to any grid, lists the role values (`camera`, `mount`, `focuser`, `filter`, `guidecamera`, `guidest4`, `gps`, `dome`, `weather`, `driver`). The other modules use them like this: choosing an optic fills in the focal length and diameter, choosing a location fills in latitude, longitude and altitude, choosing an equipment set resolves its rig's devices by role (see [Equipment rigs](#equipment-rigs)).

Exposed properties — only `equipments`/`locations`/`optics`/`servers` are
actually defined by `GlobalDatastore`'s own JSON model. `devices`,
`devicesactions`, `server`, `serveractions` and `startup` are not specific
to it: they come from the generic `IndiModule` base every INDI-connected
module shares (same property/element shape on Focus, Guider, Navigator,
…) - `GlobalDatastore` just happens to be an `IndiModule` too, like every
other module in the dump:

| Property | Role |
|---|---|
| `devices` *(generic)* | Selected equipment set and GPS (`equipments`, `gps`) |
| `devicesactions` *(generic)* | Buttons: connect/disconnect the devices, load the configurations (`condevs`, `discondevs`, `loadconfs`) |
| `server` *(generic)* | INDI server host and port (`host`, `port`) |
| `serveractions` *(generic)* | Buttons: connect/disconnect the INDI server (`conserv`, `disconserv`) |
| `startup` *(generic)* | Auto-start checkboxes (`indiatstart`, `devatstart`, `confsatstart`) |
| `equipments` | Grid of equipment sets |
| `locations` | Grid of locations (icons `refresh` = read the GPS, `add` = add the current line) |
| `optics` | Grid of optics |
| `servers` | Grid of INDI servers |

All its properties are handled with the standard messages (`SV`, `SA`, `GC`…, `I3`/`I4` on `locations`); a generic client displays them like any other module. Rooster presents them in a dedicated tab of its settings page, keeping the properties that have a profile (`hasprofile`) and grouping them by `level1`/`level2`.

## File system {#fichiers}

The server publishes the list of the files it produces (images, sequences, archives) in the `--webroot` folder, without the client having to query for it. This mechanism is independent of the modules.

### In the dump: `d.files`

```json
"files": {
  "folders": ["", "/Allsky", "/Sequencer/gam Cyg/LIGHT/Luminance"],
  "files": ["/image1.jpeg", "/report.txt"],
  "selectedfolder": "/home/gilles/ostmedia"
}
```

| Field | Content |
|---|---|
| `folders` | **All** the sub-folders of the webroot, recursively, paths relative to the webroot starting with `/`. The root is the empty string `""`. Not sorted. |
| `files` | The files of the **selected folder only** (not recursive), paths relative to the webroot starting with `/`. All files, no extension filter. |
| `selectedfolder` | The selected folder, as an **absolute path on the server's file system** (not a relative one). |

There is no pagination and no size limit: on a very full webroot, the list can be long.

### Choosing the folder: `FS`

[`FS`]({{% relref "client-messages.en.md" %}}#fs) designates the folder to watch and list files from. The server watches **a single** folder for file content at a time; the folder tree itself (`folders`) is tracked independently, see below.

{{% notice style="warning" title="The selected folder is server-wide" %}}
There is no per-client folder: an `FS` changes the file list seen by **all** connected clients. A client should not use it for simple "local" browsing if other clients may be connected.

The path **is validated**: the target must exist and resolve inside the webroot (no `../` escape). An invalid request is rejected server-side (logged, no state change) — it does not silently return an empty list.
{{% /notice %}}

A successful `FS` replaces the file list wholesale: the client receives one [`uc`]({{% relref "server-messages.en.md" %}}#uc) `files` message with the complete new list, not a stream of `af`/`df` — selecting a folder is not a filesystem mutation, nothing was actually added or removed. There is **no** message announcing the new `selectedfolder` itself, which only exists in the dump.

### Folder tree vs. selected folder's files

`folders` (the whole recursive tree) and `files` (the selected folder's content) do not share the same scope:

| | Scope | Live updates |
|---|---|---|
| `folders` / `ad` / `dd` | The **whole webroot**, recursively — independent of what is currently selected | Always, regardless of the current `FS` selection |
| `files` / `af` / `df` | **The selected folder only** | Only for changes to the folder the last `FS` selected |

A folder created or deleted anywhere in the webroot is reported live via `ad`/`dd` even if no client currently has it selected. A file created or deleted is only reported via `af`/`df` if it happens in the folder a client's `FS` last selected — `files`/`af`/`df` say nothing about other folders' content, a client has to `FS` into them to find out.

### Updates: `af` / `df` / `ad` / `dd`

When the folder tree or the selected folder's content actually changes, the server sends one message per affected path — the value is the bare path itself, not wrapped in an object or array:

```json
{ "af": "/Sequencer/gam Cyg/LIGHT/Luminance/img_001.FITS" }
{ "df": "/report.txt" }
{ "ad": "/Sequencer/new target" }
```

| Key | Meaning |
|---|---|
| `af` | File appeared in the selected folder |
| `df` | File disappeared from the selected folder |
| `ad` | Sub-folder appeared anywhere in the webroot |
| `dd` | Sub-folder disappeared anywhere in the webroot |

Each message carries exactly one path (N files = N messages) — see [`af`/`df`/`ad`/`dd`]({{% relref "server-messages.en.md" %}}#af) for the full reference. A rename is reported as a deletion followed by a creation: the server diffs a before/after listing, it does not detect renames as such.

After the per-path messages, the server sends [`uc`]({{% relref "server-messages.en.md" %}}#uc) `files` and/or `folders` with the complete updated list — but only for whichever of the two actually changed on this pass, never unconditionally. A client can therefore either apply the per-path events incrementally, or simply replace its list(s) with the matching `uc` message(s).

### Building a file URL {#building-a-file-url}

The paths in `files` are relative to the webroot and start with `/`. A file's URL is the server's media base URL (`http(s)://hostname/ostmedia/`, see the "Media URLs" note of the [Data model]({{% relref "structure.en.md" %}})) followed by the path. Mind the leading `/`: concatenating it to a base that already ends with `/` gives a double `//`.

### What the event does not do

The server detects the **addition, removal and renaming** of files, not a change to the content of an existing file: an image rewritten under the same name produces no event. This is the case for the modules' preview images, whose URL stays identical on every shot: a client must add a cache-busting parameter (`?t=` + timestamp) when it reloads an image after an update of its property.

## File export {#file-export}

A server-wide selection of webroot paths (files and/or folders, same convention as `folders`/`files` above) that can be zipped up and downloaded - independent of the folder/file browsing above, and of any module.

| Command | Effect |
|---|---|
| [`FA`]({{% relref "client-messages.en.md" %}}#fa) | Add/remove one path from the selection |
| [`FC`]({{% relref "client-messages.en.md" %}}#fc) | Clear the selection |
| [`FZ`]({{% relref "client-messages.en.md" %}}#fz) | Snapshot the selection and start a new zip job |

`controllerdata.selecteditems` (a plain list of paths) tracks the current selection, updated on every `FA`/`FC`. It is left untouched by `FZ`, so a second, independent job can be started right away from the same or an adjusted selection.

`controllerdata.zipjobs` is the list of export jobs, running and finished:

```json
"zipjobs": [
  { "id": "3", "state": "running", "link": "", "createdat": 1731600000000 },
  { "id": "2", "state": "done", "link": "/exports/export-2.zip", "createdat": 1731599000000 }
]
```

| Field | Content |
|---|---|
| `id` | Job identifier, unique for the server's lifetime |
| `state` | `running`, `done` or `error` |
| `link` | Webroot-relative path of the finished archive, see [Building a file URL](#building-a-file-url) - empty until `done` |
| `createdat` | Epoch milliseconds, when the job was started |

{{% notice style="tip" title="No dedicated job-completion message" %}}
Like `YA`/`YZ` for the embedded INDI server, there is no acknowledgment of a job's own completion beyond the `uc` `zipjobs` update that happens to carry its new `state` - a client watching one job has to re-check `zipjobs` as a whole each time it changes, not just whatever triggered the update.
{{% /notice %}}

{{% notice style="note" title="Finished jobs are not cleaned up yet" %}}
A job's entry and its archive both stay around indefinitely once `done` - there is no expiry or manual removal yet. Large or repeated exports accumulate in `/exports` like any other webroot content.
{{% /notice %}}
