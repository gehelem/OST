[![CMake](https://github.com/gehelem/OST/actions/workflows/cmake.yml/badge.svg)](https://github.com/gehelem/OST/actions/workflows/cmake.yml)
[![GitLab build](https://gitlab.ostserver.fr/ost/ostserver/badges/main/pipeline.svg?key_text=build&key_width=40)](https://gitlab.ostserver.fr/ost/ostserver/-/pipelines)
[![GitLab test](https://gitlab.ostserver.fr/ost/ostserver/badges/main/pipeline.svg?key_text=test&key_width=35)](https://gitlab.ostserver.fr/ost/ostserver/-/pipelines)

- Documentation: https://documentation.ostserver.fr/
- Live demo: https://demo.ostserver.fr/

# OST - Observatoire Sans Tête

> /!\ Work in progress — functional but evolving fast.

"Observatoire Sans Tête" is a joke with my friend Bob, a word-for-word French translation of "Headless Observatory".
The goal: a server you control remotely from any browser, with no screen or keyboard attached to the machine running it.

OST is inspired by great open-source projects like [AstroPhoto Plus](https://astrophotoplus.gulinux.net/) and [MobIndi](https://github.com/pludov/mobindi), and by commercial solutions like ASIAIR and Stellarmate.
The main difference: it's written in C++/Qt, talks to hardware through INDI, and exposes everything over WebSocket + JSON to any browser-based frontend.

## What it does

OST runs as a background service and orchestrates a full astrophotography session:

| Module | Function |
|---|---|
| **Focus** | Autofocus via V-curve and HFR minimisation (SCXML state machine) |
| **Guider** | Built-in autoguiding, no external software: calibration, drift monitoring and correction |
| **Sequencer** | Automated acquisition sequences (frame type, filter, gain, exposure) |
| **Navigator** | Plate solving (StellarSolver) and automatic field centering |
| **Planner** | Orchestrates Navigator + Sequencer for a list of objects |
| **Polar** | Polar alignment via the 3-image method |
| **Inspector** | Optical quality analysis (HFR map, aberration map, corner mosaic) and collimation assistant |
| **Allsky** | All-sky camera: keogram, max stacking, timelapse, weather overlay |
| **Stacker** | Live stacking of incoming frames |
| **Dof Assistant** | Dark/offset and flat calibration libraries |
| **Park Manager** | Automated opening and closing of the observatory |
| **Monitor** | Session event monitoring and logging |
| **Meteo** | Graphs any INDI device property over time (typically a weather station) |
| **IndiPanel** | Raw control panel for all connected INDI devices |

Modules communicate with each other (e.g. Sequencer triggers autofocus, suspends guiding during focus).

## Architecture

- **Backend**: C++17 / Qt6, communicates with hardware via INDI protocol
- **Frontend**: vanilla JavaScript web app (in `front/`), served by Nginx, talks to the backend over WebSocket
- **Protocol**: JSON messages over WebSocket
- **Packaging**: Ubuntu 26.04 (GitLab packages and Launchpad PPA), Fedora, Arch Linux

## Installing

One script installs everything on a single machine (backend, web UI, nginx, INDI, astrometry.net), and handles later updates too:

```shell
wget https://documentation.ostserver.fr/ostserver.sh
chmod +x ostserver.sh
./ostserver.sh
```

| System | Package source |
|---|---|
| Ubuntu 26.04 (amd64) | GitLab or Launchpad PPA |
| Ubuntu 26.04 (arm64, Raspberry Pi) | Launchpad PPA |
| Fedora (amd64) | GitLab |
| Arch Linux (amd64) | GitLab |

See the [documentation](https://documentation.ostserver.fr/) for the step-by-step guide and the manual procedure.

OST is meant for a local network or a VPN. Do not expose it directly to the internet.

## Building from source

On Ubuntu 26.04:

```shell
sudo add-apt-repository ppa:mutlaqja/ppa
sudo apt update
sudo apt install build-essential cmake git pkg-config \
    qt6-base-dev qt6-tools-dev-tools qt6-l10n-tools qt6-scxml-dev \
    qt6-websockets-dev libgl-dev libeigen3-dev zlib1g-dev \
    libcfitsio-dev libnova-dev libindi-dev indi-bin \
    libstellarsolver-dev wcslib-dev libraw-dev libgsl-dev \
    libopencv-dev libsecret-1-dev \
    libavahi-client-dev libavahi-common-dev

mkdir build && cd build
cmake ..
make -j$(nproc)
```

If running headless (no display), add this to `.bashrc`:
```shell
export QT_QPA_PLATFORM=offscreen
```

## Running

```shell
ostserver --webroot=/path/to/media --libpath=/path/to/modules \
          --lng=fr --loglevel=2 --grant=0
```

Then open `http://<your-machine-ip>` in any browser.

## Platforms

Runs on Raspberry Pi 4 (64-bit), mini-PCs and virtual machines, on the systems listed above.
Other Linux distributions with Qt6 and INDI 2 may work but are untested.
