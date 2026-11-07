---
title: Module development
weight: 20
description: "How to write an OST module: from framework basics to modules driving INDI hardware"
---

This section documents how to write an OST module — the building block that exposes a feature (hardware control, processing, business logic) to the rest of the server and to connected clients.

The content is organized into three chapters, to be followed in order by anyone new to the topic:

1. **[Basics]({{% relref "basics/_index.en.md" %}})** — everything that requires no hardware at all: a module's skeleton, the data model (properties/elements), the framework's mechanisms (automatic updates, grids, graphs, lists of values, profiles) and the master/slave relationship between modules.
2. **[INDI modules]({{% relref "indi-modules/_index.en.md" %}})** — what's added when a module actually drives an INDI device (camera, mount, filter wheel...).
3. **[Miscellaneous]({{% relref "misc/_index.en.md" %}})** — whatever doesn't fit into either of the two previous categories.

Each concept is illustrated with a real, minimal example module from the [`ost/ostmodules`](https://gitlab.ostserver.fr/ost/ostmodules) repository, built for this documentation and meant to be read, copied, and modified.

{{% children description="true" %}}
