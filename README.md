# OpenSense

Native GTK4 hardware control and monitoring for Acer Nitro and Predator laptops on Linux, powered by [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense).

![OpenSense dashboard](docs/images/opensense.png)

## Features

- **Fan control**: Auto, Max, and Custom modes with real CPU and GPU RPM telemetry.
- **Monitoring**: CPU and GPU temperature, load, frequency, and history charts (with wake-safe NVIDIA NVML).
- **Power plan**: Separate AC and Battery profiles with persistence and automatic switching on power change.
- **Hardware settings**: 80% battery limiter, battery calibration, USB charging cutoff, keyboard backlight/RGB, LCD override, and NitroSense key shortcut.

## Installation

Download `.rpm`, `.deb`, or `.pkg.tar.zst` packages from [GitHub Releases](https://github.com/enthonyaraujo/opensense/releases) and install with your package manager:

- **Fedora**: `sudo dnf install ./opensense-*.rpm`
- **Ubuntu / Debian**: `sudo apt install ./opensense_*.deb`
- **Arch Linux**: `sudo pacman -U ./opensense-*.pkg.tar.zst`

The package bundles the `Linuwu-Sense` driver via DKMS (x86-64, Linux 6.14+) and enables it automatically on supported hardware. With Secure Boot enabled, the system DKMS signing key must be enrolled.

## Build from Source

```bash
git clone --recurse-submodules https://github.com/enthonyaraujo/opensense.git
cd opensense
meson setup build
meson compile -C build
sudo meson install -C build
```

Build dependencies:

- **Fedora**: `gcc gtk4-devel glib2-devel meson ninja-build pkgconf-pkg-config polkit`
- **Ubuntu / Debian**: `build-essential libgtk-4-dev libglib2.0-dev meson ninja-build pkg-config policykit-1`
- **Arch Linux**: `base-devel gtk4 glib2 meson ninja polkit`

When installing from source without a distribution package, use **Settings -> Driver & System** inside the app to install and load `Linuwu-Sense` (requires `dkms` and kernel headers).

## Patches to Linuwu-Sense

Native packages apply the [OpenSense patch series](packaging/dkms/patches/) to a build copy of the pinned [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense) source. DKMS receives that C source.

The packaged driver checks firmware acknowledgements for fan changes. On supported models, **Settings → Driver** also reports SYS2 and GPU2 fan speeds. See [fan controls and telemetry](docs/fan-protocol.md) for the protocol comparison, limitations and build tests.

## License

- OpenSense: GPL-3.0-or-later ([LICENSE](LICENSE))
- Linuwu-Sense: GPL-3.0 (`drivers/Linuwu-Sense`)
