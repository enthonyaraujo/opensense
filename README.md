# OpenSense

Native GTK4 hardware control and monitoring for Acer Nitro and Predator laptops on Linux, powered by **OpenSense Driver**, based on [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense).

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

The package builds OpenSense Driver through DKMS (x86-64, Linux 6.14+ with matching headers) and enables it on supported hardware. With Secure Boot enabled, enroll the system DKMS signing key.

### Upgrading from Linuwu-Sense

Upgrade OpenSense in place. If `linuwu_sense` is running, the app continues using it until you reboot. **Settings → Driver** shows the active driver. After reboot, check `lsmod | grep '^opensense '` and `dkms status opensense-driver`. If a build failed, install matching headers and run **Repair / Rebuild**.

The migration keeps group members and the numeric group ID. It renames the managed group to `opensense` when safe and keeps `linuwu_sense` when both groups exist or a separate Linuwu-Sense installation uses it. Only OpenSense-owned DKMS registrations are retired. Replaced legacy configuration files are backed up with the suffix `.opensense-backup`. If a custom startup rule explicitly loads the old module, review it before rebooting.

## Build from Source

```bash
git clone --recurse-submodules https://github.com/enthonyaraujo/opensense.git
cd opensense
meson setup build
meson compile -C build
sudo meson install -C build
```

Build dependencies:

- **Fedora**: `gcc gtk4-devel glib2-devel meson ninja-build pkgconf-pkg-config polkit patch`
- **Ubuntu / Debian**: `build-essential libgtk-4-dev libglib2.0-dev meson ninja-build pkg-config policykit-1 patch`
- **Arch Linux**: `base-devel gtk4 glib2 meson ninja polkit patch`

For a source installation, use **Settings → Driver** to install and load OpenSense Driver (requires `dkms` and kernel headers).

To build the Arch package from the current commit, run these commands from the repository root. Use a fresh build directory so an older release archive cannot be reused.

```bash
out=$(mktemp -d)
cp packaging/arch/* "$out/"
git archive --prefix=opensense-0.2.0/ -o "$out/opensense-0.2.0.tar.gz" HEAD
(cd "$out" && makepkg)
```

## Patches to Linuwu-Sense

Meson applies the [OpenSense patch series](packaging/dkms/patches/) by Enthony Araujo to a build copy of the pinned [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense) source. The original credits and licensing notices remain in the C source. Run `modinfo opensense` to see module credits.

The packaged driver checks firmware acknowledgements for fan changes. On supported models, **Settings → Driver** also reports SYS2 and GPU2 fan speeds. See [fan controls and telemetry](docs/fan-protocol.md) for the protocol comparison, limitations and build tests.

## License

- OpenSense: GPL-3.0-or-later ([LICENSE](LICENSE))
- Linuwu-Sense: GPL-3.0 (`drivers/Linuwu-Sense`)
