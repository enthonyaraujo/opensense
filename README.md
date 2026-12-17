# OpenSense

Native GTK4 hardware control and monitoring for Acer Nitro and Predator laptops on Linux, powered by **OpenSense Driver**, based on [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense).

![OpenSense dashboard](docs/images/opensense.png)

## Features

- **Fan control**: Auto, Max, and Custom modes with real CPU and GPU RPM telemetry.
- **Monitoring**: CPU and GPU temperature, load, frequency, and history charts (with wake-safe NVIDIA NVML).
- **Power plan**: Separate AC and Battery profiles with persistence and automatic switching on power change. [NVIDIA and Eco adjustments](docs/gpu-profiles.md) are available on verified hardware.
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

If OpenSense previously kept `linuwu_sense` for a separate Linuwu-Sense installation, a later package upgrade renames the group and updates the OpenSense permission rules once that installation and module are gone, provided the name `opensense` is available.

## Build from Source

```bash
git clone https://github.com/enthonyaraujo/opensense.git
cd opensense
meson setup build
meson compile -C build
sudo meson install -C build
```

Build dependencies:

- **Fedora**: `gcc gtk4-devel glib2-devel meson ninja-build pkgconf-pkg-config polkit`
- **Ubuntu / Debian**: `build-essential libgtk-4-dev libglib2.0-dev meson ninja-build pkg-config policykit-1`
- **Arch Linux**: `base-devel gtk4 glib2 meson ninja polkit`

For a source installation, use **Settings → Driver** to install and load OpenSense Driver (requires `dkms` and kernel headers).

To build the Arch package from the current commit, run these commands from the repository root. Use a fresh build directory so an older release archive cannot be reused.

```bash
out=$(mktemp -d)
cp packaging/arch/* "$out/"
git archive --prefix=opensense-0.3.0/ -o "$out/opensense-0.3.0.tar.gz" HEAD
(cd "$out" && makepkg)
```

## OpenSense Driver source

The DKMS version is tracked separately from the application version and changes when the kernel module source changes.

The complete [OpenSense Driver source](drivers/opensense/) is included in this repository. Meson ships that source directly in the DKMS payload. The original credits and licensing notices remain in the C source. Run `modinfo opensense` to see module credits.

The packaged driver checks firmware acknowledgements for fan changes. On supported models, **Settings → Driver** also reports SYS2 and GPU2 fan speeds. See [fan controls and telemetry](docs/fan-protocol.md) for the protocol comparison, limitations and build tests.

## License

- OpenSense: GPL-3.0-or-later ([LICENSE](LICENSE))
- OpenSense Driver: inherited license and notices ([driver license](drivers/opensense/LICENSE), [source provenance](drivers/opensense/README.md))
