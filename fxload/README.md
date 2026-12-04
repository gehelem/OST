# fxload (static, FX3-capable)

Prebuilt `fxload` binaries (amd64/arm64), vendored here because Ubuntu's
own `fxload` package is a 2008-era build without working FX3 support.
indi-qhy's udev rule (`85-qhyccd.rules`, shipped by `indi-3rdparty-drivers`)
calls `/sbin/fxload -t fx3 ...` to flash the Cypress EZ-USB FX3 firmware
on QHY's USB3 camera generation (QHY5III, QHY600, ...) on every USB
connect. With the distro binary this silently fails to work: the camera
stays in bootloader mode (`lsusb` shows a bare "Cypress WestBridge"
instead of the QHY product).

## Source

Built from libusb's own `examples/fxload.c`/`ezusb.c`
(github.com/libusb/libusb), commit `bdd707909c2c897b8b70aa1fe3b10fb280cd75c6`.
License: GPL-2.0-or-later (SPDX header in `examples/fxload.c` itself).

## Build

```
git clone --depth 1 https://github.com/libusb/libusb.git
cd libusb
./autogen.sh
# amd64
./configure --disable-shared --enable-static --disable-udev
# arm64 (needs gcc-aarch64-linux-gnu)
./configure --host=aarch64-linux-gnu CC=aarch64-linux-gnu-gcc --disable-shared --enable-static --disable-udev
make
cd examples && make fxload
strip fxload
```

`--disable-udev` keeps the result dependency-free beyond libc (no
libusb/libudev shared libs to find at runtime on the target machine) -
confirmed via `readelf -d`, `NEEDED` lists only `libc.so.6`.

## Usage

Installed by `ostserver-installer.sh` over the distro's own
`/usr/sbin/fxload` on Ubuntu - the existing `85-qhyccd.rules` udev rule
then picks it up automatically, no rule changes needed.
