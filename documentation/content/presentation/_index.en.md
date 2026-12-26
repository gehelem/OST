---
title: Presentation
weight : 10
---

## Why "Observatoire Sans Tête"?

This name comes from a joke with my friend Bob, which consists of translating word for word "Headless Observatory".
This term captures the intended goal: an autonomous server that can be controlled remotely.

## What is OST?

OST is an autonomous astrophotography platform. It runs as a background service on a dedicated machine — Raspberry Pi, mini-PC, or virtual machine — and is operated from any web browser on the local network, with no screen or keyboard attached to the control machine.

The goal is to run a complete observation session from a couch, another room, or remotely over VPN: polar alignment, pointing, focusing, guiding, acquisition, and night documentation.

{{% notice style="warning" title="Local network or VPN — not for direct internet exposure" %}}
OST's built-in access control is basic (a simple grant level: disabled, read-only, or full access) and isn't meant to withstand a hostile internet-facing deployment. The recommended usage is on your local network, or reached remotely over a VPN — not exposed directly to the internet without deliberate, informed security hardening on your part. The SSL/reverse-proxy setup used for the public demo site was built to keep that specific demo clean, not as a security guarantee for a real deployment.
{{% /notice %}}

## Architecture

OST is built on a client-server architecture:

| Component | Role |
|---|---|
| **OST server** | C++/Qt application running in the background, drives devices via the INDI protocol |
| **Web interface** | JavaScript client served by Nginx, communicates with the server over WebSocket |
| **INDI server** | Hardware abstraction layer — drivers for cameras, mounts, focusers, filter wheels, etc. |

Communication between client and server is entirely based on JSON messages exchanged over WebSocket, allowing OST to be controlled from any device with a modern browser.

## Modules

OST is organised into independent modules, each dedicated to a specific function:

| Module | Function |
|---|---|
| **Sequencer** | Automated acquisition: sequences of frames by type, filter, gain and duration |
| **Guider** | Built-in autoguiding, no external software: calibration, drift monitoring and corrections |
| **Navigator** | Plate solving and automatic centering on a target |
| **Planner** | Orchestration of an object list: centering then acquisition for each entry |
| **Polar** | Polar alignment using the 3-image method |
| **Focus** | Autofocus via V-curve with HFR minimisation |
| **Inspector** | Optical quality analysis: HFR map, aberration map, corner mosaic |
| **IndiPanel** | Raw control panel for all connected INDI devices |
| **Allsky** | Wide-angle camera: keogram, stacking, timelapse and weather overlay |
| **Park Manager** | Automated opening and closing of the observatory |
| **Monitor** | Session event monitoring and logging |
| **Stacker** | Live-stacks incoming frames into a running accumulated image |
| **Dof Assistant** | Generates and runs dark/offset and flat calibration-frame libraries |
| **Meteo** | Watches and graphs any INDI device property over time (typically a weather station) |

## Inspirations

OST draws on many other open-source projects:
- https://github.com/GuLinux/AstroPhoto-Plus
- https://github.com/pludov/mobindi
- https://www.indigo-astronomy.org/for-users.html

Of course, inspiration also comes from commercial solutions:
- ASIAIR
- Stellarmate

## Technologies

| Area | Technology |
|---|---|
| Server | C++17, Qt6, libnova, cfitsio, libindi, StellarSolver |
| Web interface | JavaScript, HTML, CSS |
| Web server | Nginx |
| Protocol | INDI, WebSocket, JSON |
| Video | ffmpeg (allsky timelapse) |
| Packaging | Ubuntu (GitLab and Launchpad PPA), Fedora, Arch Linux |
