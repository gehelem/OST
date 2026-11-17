---
title: Server → Client Messages
weight: 40
description: "All JSON messages sent by the OST server to connected clients"
---

## Message format

Every message is a JSON object with **one top-level key**. That key encodes the event type and may include a human-readable description separated by a dash:

```
"aa-dump all data"   →  event type = first 2 characters = "aa"
"ea"                 →  event type = "ea"
"d"                  →  event type = "d" (single character)
```

Clients should match on the **first 1 or 2 characters** of the key, not the full string, since the description part can change.

All server-sent event keys are **lowercase** (e.g. `d`, `ea`, `ap`, `gc`).

---

## Event type index

| Key | Description |
|---|---|
| [`d`](#d) | Full initial dump (response to `DU`) |
| [`aa`](#aa) | Full module dump (module loaded/reloaded) |
| [`ap`](#ap) | Full property replacement |
| [`ea`](#ea) | Set all element values for a property |
| [`ee`](#ee) | Set one element value |
| [`ev`](#ev) | Set element value with updated constraints |
| [`el`](#el) | Element's own local LOV changed |
| [`ps`](#ps) | Property status and enabled update |
| [`dm`](#dm) | Module deleted |
| [`dp`](#dp) | Property deleted |
| [`de`](#de) | Element deleted |
| [`gc`](#gc) | Grid line created |
| [`gu`](#gu) | Grid line updated |
| [`gd`](#gd) | Grid line deleted |
| [`gr`](#gr) | Grid reset (all rows cleared) |
| [`lc`](#lc) | LOV created or merged |
| [`lu`](#lc) | LOV replaced |
| [`ld`](#lc) | LOV deleted |
| [`fs`](#fs) | Profile saved |
| [`fl`](#fs) | Profile loaded |
| [`fc`](#fs) | Profile has unsaved changes |
| [`l`](#l) | Log entry |
| [`lr`](#lr) | Full log history replaced (response to `LP`) |
| [`uc`](#uc) | Controller data update |
| [`af`](#af) | File added |
| [`df`](#af) | File deleted |
| [`ad`](#af) | Directory added |
| [`dd`](#af) | Directory deleted |
| [`qa`](#qa) | Answer to a module query (inter-module mechanism, not client-facing) |
| [`xx`](#xx) | Keepalive pong |

---

## `d` — Full initial dump {#d}

Sent in response to a `DU` request. Contains everything: all modules, logs, file lists, and controller data. The keys of `controllerdata` and `files` are detailed in [Controller, GlobalDatastore and files]({{% relref "controller.en.md" %}}); the example below only shows a few of them.

```json
{
  "d": {
    "grant-client": "1",
    "grant-server": "0",
    "serverlng": "en",
    "m": {
      "Focus": {
        "infos": { "modulelabel": "Focus", "description": "..." },
        "f": { "name": "default", "changed": false },
        "l": {
          "myLov": { "label": "My LOV", "type": "string", "values": { "a": "Option A" } }
        },
        "p": {
          "parameters": {
            "label": "Parameters",
            "order": "10",
            "level1": "Focus",
            "level2": "Config",
            "status": 0,
            "permission": 2,
            "enabled": true,
            "showElts": true,
            "hasGrid": false,
            "hasGraph": false,
            "rule": 0,
            "badge": false,
            "preicon1": "", "preicon2": "", "posticon1": "", "posticon2": "",
            "hasprofile": true,
            "freevalue": "",
            "e": {
              "iterations": {
                "type": "int",
                "label": "Iterations",
                "order": "10",
                "hint": "",
                "autoupdate": false,
                "badge": false,
                "directedit": false,
                "value": 5,
                "min": 1,
                "max": 20,
                "step": 1,
                "format": "",
                "slider": 0
              }
            }
          }
        }
      }
    },
    "files": {
      "folders": ["", "/Allsky", "/Allsky/archives"],
      "files": ["/image.jpeg"],
      "selectedfolder": "/home/user/ostmedia"
    },
    "logs": [
      { "d": "2024-01-01T12:00:00.000", "c": "Focus", "t": "Module loaded", "l": 1 }
    ],
    "controllerdata": {
      "profiles": {
        "Focus": ["default", "test"]
      },
      "currentconf": "default"
    },
    "lovs": {
      "sharedLov": { "label": "Shared LOV", "type": "string", "values": {} }
    }
  }
}
```

{{% notice style="warning" title="Wire format abbreviations" %}}
`m` = modules, `p` = properties, `e` = elements, `l` = globallovs, `f` = profile.
Normalize these to their full names when storing internally.
{{% /notice %}}

---

## `aa` — Full module dump (module loaded/reloaded) {#aa}

Sent when a module is loaded or reloaded at runtime. Contains the complete module state. Key starts with `"aa"`.

```json
{
  "aa-dump all data": {
    "Guider": {
      "infos": { "modulelabel": "Guider", "description": "..." },
      "f": { "name": "default", "changed": false },
      "l": {},
      "p": {
        "status": { ... }
      }
    }
  }
}
```

---

## `ap` — Full property replacement {#ap}

Replaces one or more properties entirely. Key starts with `"ap"`.

```json
{
  "ap-dump all property data": {
    "Focus": {
      "p": {
        "parameters": {
          "label": "Parameters",
          "status": 0,
          "permission": 2,
          "enabled": true,
          "showElts": true,
          "hasGrid": false,
          "hasGraph": false,
          "rule": 0,
          "e": {
            "iterations": {
              "type": "int",
              "value": 7,
              "min": 1, "max": 20, "step": 1,
              "label": "Iterations", "order": "10", "hint": "",
              "autoupdate": false, "badge": false, "directedit": false,
              "format": "", "slider": 0
            }
          }
        }
      }
    }
  }
}
```

---

## `ea` — Set all element values (property-level update) {#ea}

The most common update message. Sends the current values of all elements in a property. Contains values only — no metadata. Key is exactly `"ea"`.

```json
{
  "ea": {
    "Allsky": {
      "p": {
        "coming": {
          "e": {
            "sunrise": { "hh": 7, "mm": 6, "ss": 51 },
            "sunset":  { "hh": 21, "mm": 15, "ss": 1 }
          }
        }
      }
    }
  }
}
```

For simple types (`int`, `float`, `bool`, `string`, `light`), the value is a scalar:
```json
{
  "ea": {
    "Focus": {
      "p": {
        "parameters": {
          "e": {
            "iterations": 5,
            "exposure": 3.5,
            "active": true
          }
        }
      }
    }
  }
}
```

---

## `ee` — Set one element value {#ee}

Updates a single element's value. Same format as `ea` but for one element only. Key is exactly `"ee"`.

```json
{
  "ee": {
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
```

{{% notice style="note" title="`ee` is backend-initiated only" %}}
`ee` is only ever sent on the backend's own initiative (e.g. a device-driven value change, internal polling) — never as a direct response to a client write. Any response to a client-initiated `SV` or `SA` is always a full-property `ea`, regardless of how many elements actually changed.
{{% /notice %}}

---

## `ev` — Set element with metadata {#ev}

Updates an element's value and its constraints (min, max, format). Key starts with `"ev"`.

```json
{
  "ev-set one element value/min/max/format ": {
    "Focus": {
      "p": {
        "parameters": {
          "e": {
            "temperature": {
              "value": 12.5,
              "min": -40.0,
              "max": 80.0,
              "format": "%.1f"
            }
          }
        }
      }
    }
  }
}
```

---

## `el` — Local LOV changed {#el}

Sent when an element's own local list of values (`listOfValues`) is added to, updated, or cleared on the server's own initiative — e.g. a filter wheel's slot names being (re)read from the device. Key starts with `"el"`. Same payload shape as [`ev`](#ev) (current value, constraints, and `listOfValues` are all included), but unlike `ev` this never marks a `hasprofile` property's profile as changed ([`fc`](#fs)): a local LOV is decorative, not a stored profile value.

```json
{
  "el-element's own local lov changed": {
    "Sequencer": {
      "p": {
        "sequence": {
          "e": {
            "filter": {
              "value": 1,
              "listOfValues": { "1": "Luminance", "2": "Red", "3": "Green", "4": "Blue" }
            }
          }
        }
      }
    }
  }
}
```

---

## `ps` — Property status update {#ps}

Updates only the `status` and `enabled` fields of a property. Key starts with `"ps"`.

```json
{
  "ps-only property state": {
    "Focus": {
      "p": {
        "autofocus": {
          "status": 2,
          "enabled": true
        }
      }
    }
  }
}
```

Status values: `0` Standby · `1` OK · `2` Busy · `3` Error

---

## `dm` — Module deleted {#dm}

Sent when a module is unloaded. The client should remove all data for this module. Key starts with `"dm"`.

```json
{
  "dm-delete/remove module": {
    "Focus": {}
  }
}
```

---

## `dp` — Property deleted {#dp}

Sent when a property is removed from a module. Key starts with `"dp"`.

```json
{
  "dp-delete/remove property": {
    "Focus": {
      "p": {
        "oldProperty": ""
      }
    }
  }
}
```

---

## `de` — Element deleted {#de}

Sent when an element is removed from a property (not the whole property - see `dp` above). Key starts with `"de"`.

```json
{
  "de-delete/remove element": {
    "Allsky": {
      "p": {
        "actions": {
          "e": {
            "startsequence": ""
          }
        }
      }
    }
  }
}
```

---

## `gc` — Grid line created {#gc}

Sent after a new row is added to a grid property. Key starts with `"gc"`.

```json
{
  "gc-grid new line ": {
    "Sequencer": {
      "p": {
        "sequence": {
          "i": 3,
          "values": {
            "target": "M31",
            "exposure": 120,
            "count": 10
          }
        }
      }
    }
  }
}
```

`i` is the index of the newly created row. `values` is an object keyed by element name.

---

## `gu` — Grid line updated {#gu}

Sent when an existing grid row is modified. Key starts with `"gu"`.

```json
{
  "gu-grid update line": {
    "Sequencer": {
      "p": {
        "sequence": {
          "i": 1,
          "values": {
            "target": "M42",
            "exposure": 60,
            "count": 20
          }
        }
      }
    }
  }
}
```

---

## `gd` — Grid line deleted {#gd}

Sent when a grid row is removed. Key starts with `"gd"`.

```json
{
  "gd-grid delete line": {
    "Sequencer": {
      "p": {
        "sequence": {
          "i": 0
        }
      }
    }
  }
}
```

`i` is the (zero-based) index of the deleted row. Rows after `i` shift down by one.

---

## `gr` — Grid reset {#gr}

Clears the entire grid for a property. Key starts with `"gr"`.

```json
{
  "gr-grid reset": {
    "Sequencer": {
      "p": {
        "sequence": {}
      }
    }
  }
}
```

---

## `lc` / `lu` / `ld` — LOV events {#lc}

**`lc` — LOV created/merged** (key starts with `"lc"`):

Module LOV:
```json
{
  "lc-lov create": {
    "Focus": {
      "l": {
        "myLov": {
          "label": "My LOV",
          "type": "string",
          "values": { "a": "Option A", "b": "Option B" }
        }
      }
    }
  }
}
```

Controller LOV (no module wrapper, uses `lovs` key):
```json
{
  "lc-lov create": {
    "lovs": {
      "sharedLov": {
        "label": "Shared LOV",
        "type": "string",
        "values": { "x": "Value X" }
      }
    }
  }
}
```

**`lu` — LOV replaced** (same format as `lc`, full replacement).

**`ld` — LOV deleted** (key starts with `"ld"`):
```json
{
  "ld-lov delete": {
    "lovs": {
      "sharedLov": {}
    }
  }
}
```

---

## `fs` / `fl` / `fc` — Profile events {#fs}

Sent when a profile is saved, loaded, or modified.

```json
{
  "fs-profile saved": {
    "Focus": {
      "f": { "name": "myProfile", "changed": false }
    }
  }
}
```

| Key prefix | Event |
|---|---|
| `fs` | Profile saved |
| `fl` | Profile loaded |
| `fc` | Profile has unsaved changes |

---

## `l` — Log entry {#l}

Sent for every log message generated by the server. Key is exactly `"l"`.

```json
{
  "l": {
    "d": "2024-01-01T12:00:00.000",
    "c": "Focus",
    "t": "Autofocus completed successfully",
    "l": 1
  }
}
```

| Field | Description |
|---|---|
| `d` | ISO 8601 datetime with milliseconds |
| `c` | Context/source (module name or `"WS"`) |
| `t` | Message text (translated to client language) |
| `l` | Log level: `0` Debug · `1` Info · `2` Warning · `3` Error · `4` Critical |

---

## `lr` — Full log history replaced {#lr}

Sent to every connected client right after an [`LP`]({{% relref "client-messages.en.md" %}}#lp) purge request, one message per client since each one is re-translated to that client's own language. Key is exactly `"lr"`, value is the full remaining history, same entry shape as [`l`](#l) above. Clients replace their whole log list wholesale rather than removing the purged entries themselves - the same "no client-side mutation, the server always says what the new state is" rule every other wholesale-replace message in this protocol already follows.

```json
{
  "lr": [
    { "d": "2024-01-01T12:00:00.000", "c": "Focus", "t": "Autofocus completed successfully", "l": 1 },
    { "d": "2024-01-01T12:00:05.000", "c": "Guider", "t": "Guiding started", "l": 1 }
  ]
}
```

---

## `uc` — Controller data update {#uc}

Sent when global controller data changes: profiles, configurations, active INDI drivers, USB-serial devices for pairing (`serialdevices`), file lists (`files`, `folders`), system load (`systemwatcher`, every 10 s by default). Key starts with `"uc"`. The possible keys are described in [Controller, GlobalDatastore and files]({{% relref "controller.en.md" %}}).

```json
{
  "uc-update controller data": {
    "profiles": {
      "Focus": ["default", "highres"],
      "Guider": ["default"]
    }
  }
}
```

The payload is `{"key": value}` where `value` can be a string, array, or object. Each message carries **a single key**, and its value **entirely replaces** the previous one.

---

## `af` / `df` / `ad` / `dd` — File and folder events {#af}

Sent to all clients when the content of the watched file folder changes (see [File system]({{% relref "controller.en.md" %}}#fichiers)). Unlike other messages, the value is a **bare string**: the affected path, not wrapped in an object or array — the server only ever reports one path per message.

```json
{ "af": "/Allsky/image_001.jpeg" }
{ "df": "/Allsky/old_image.jpeg" }
```

| Key | Meaning |
|---|---|
| `af` | File added to the selected folder |
| `df` | File removed from the selected folder |
| `ad` | Sub-folder added anywhere in the webroot |
| `dd` | Sub-folder removed anywhere in the webroot |

`af`/`df` only concern the folder currently selected via [`FS`]({{% relref "client-messages.en.md" %}}#fs) — nothing is reported for other folders' content. `ad`/`dd` are global: they fire for the whole webroot tree regardless of what is currently selected. See [File system]({{% relref "controller.en.md" %}}#fichiers) for the full picture.

---

## `qa` — Answer to a module query {#qa}

{{% notice style="warning" title="Inter-module communication, not a client feature" %}}
See the note on [`QY`]({{% relref "client-messages.en.md" %}}#qy): this mechanism exists primarily for one module to query another internally. Documented here for completeness, not as a client-facing feature.
{{% /notice %}}

Reply to a [`QY`]({{% relref "client-messages.en.md" %}}#qy) query. `QY`/`qa` is a **generic, per-module request/answer mechanism**: a client (or another module, internally) asks a module a named question with parameters, and gets a named answer back. What query names a module actually understands, and what its answer looks like, is entirely up to that module — the protocol only defines the envelope, not the content.

```json
{
  "qa-query answer": {
    "Sequencer": {
      "q": {
        "query": "profileduration",
        "result": { "seconds": 3600 }
      }
    }
  }
}
```

`result` is whatever the module returned for that query — its shape depends entirely on `query`. A module with no matching case for the requested `query` name returns an empty `result`, silently.

{{% notice style="note" title="Not much to see yet" %}}
Today only the `Sequencer` module implements a real answer (`profileduration`), used internally by the Planner module rather than by any documented client workflow. No other shipped module responds meaningfully to any query name — this mechanism exists and is fully wired, but there is little to query in practice right now.
{{% /notice %}}

---

## `xx` — Keepalive pong {#xx}

Sent by the server in response to a client heartbeat (`XX`). No useful payload; clients can ignore it.

```json
{ "xx": {} }
```
