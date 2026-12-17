# PNSense — Predator/Nitro Sense for Linux

Native GTK4 hardware control and monitoring for Acer Nitro and Predator laptops on Linux, powered by **PNSense Driver**, based on [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense).

## Nitro theme comparison

Both screenshots were captured at 1100 × 700 on an Acer Nitro ANV15-51 under GNOME Wayland. The layout is the same in both captures.

| Previous palette | Updated palette |
| --- | --- |
| ![PNSense with red controls and fan rings](docs/images/pnsense-nitro-before.png) | ![PNSense with orange controls and fan rings and red temperature indicators](docs/images/pnsense.png) |
| Deep red accents | NitroSense-inspired orange accents with red temperature indicators |

## Features

- **Automatic theme**: Orange with red temperature indicators on Nitro and cyan on dark blue on Predator. PNSense uses the laptop's DMI identity and falls back to the driver family when needed.
- **Fan control**: Auto, Max, and Custom modes with real CPU and GPU RPM telemetry.
- **Monitoring**: CPU and GPU temperature, load, frequency, and history charts (with wake-safe NVIDIA NVML).
- **Power plan**: Separate AC and Battery profiles with persistence and automatic switching on power change. [NVIDIA and Eco adjustments](docs/gpu-profiles.md) are available on verified hardware.
- **Hardware settings**: 80% battery limiter, battery calibration, USB charging cutoff, keyboard backlight/RGB, LCD override, and NitroSense key shortcut.

## Installation

Download `.rpm`, `.deb`, or `.pkg.tar.zst` packages from [GitHub Releases](https://github.com/enthonyaraujo/pnsense/releases) and install with your package manager:

- **Fedora**: `sudo dnf install ./pnsense-*.rpm`
- **Ubuntu / Debian**: `sudo apt install ./pnsense_*.deb`
- **Arch Linux**: `sudo pacman -U ./pnsense-*.pkg.tar.zst`

The package builds PNSense Driver through DKMS (x86-64, Linux 6.14+ with matching headers) and enables it on supported hardware. With Secure Boot enabled, enroll the system DKMS signing key.

### Upgrading from OpenSense

Install the PNSense package directly. PNSense 0.1.0 starts a new version series and replaces the former OpenSense package. Accept the package manager's replacement prompt. Keep your existing configuration. On first use, PNSense copies saved AC and battery plans from the old configuration directory if no PNSense plan exists. It migrates the managed GNOME Nitro shortcut and enabled power service in the user session.

If `opensense` or `linuwu_sense` is already loaded, the app can continue using it until reboot. **Settings → Driver** identifies the active driver. After reboot, check `lsmod | grep '^pnsense '` and `dkms status pnsense-driver`. If the build failed, install matching kernel headers and use **Repair / Rebuild**.

The installer preserves the GID and membership when renaming a recognized hardware group. If Linuwu-Sense is still in use during installation, the PNSense Driver service retries the rename at boot after switching modules. It keeps the previous group if the new name is taken. Only managed permission rules and package-owned DKMS registrations are migrated. Independent Linuwu-Sense installations are left intact. Review any custom startup rules that explicitly load an old module.

## Build from Source

```bash
git clone https://github.com/enthonyaraujo/pnsense.git
cd pnsense
meson setup build
meson compile -C build
sudo meson install -C build
```

Build dependencies:

- **Fedora**: `gcc gtk4-devel glib2-devel meson ninja-build pkgconf-pkg-config polkit`
- **Ubuntu / Debian**: `build-essential libgtk-4-dev libglib2.0-dev meson ninja-build pkg-config policykit-1`
- **Arch Linux**: `base-devel gtk4 glib2 meson ninja polkit`

For a source installation, use **Settings → Driver** to install and load PNSense Driver (requires `dkms` and kernel headers).

To build the Arch package from the current commit, run these commands from the repository root. Use a fresh build directory so an older release archive cannot be reused.

```bash
out=$(mktemp -d)
cp packaging/arch/* "$out/"
git archive --prefix=pnsense-0.1.0/ -o "$out/pnsense-0.1.0.tar.gz" HEAD
(cd "$out" && makepkg)
```

## PNSense Driver source

The DKMS version is tracked separately from the application version and changes when the kernel module source changes.

The complete [PNSense Driver source](drivers/pnsense/) is included in this repository. Meson ships that source directly in the DKMS payload. The original credits and licensing notices remain in the C source. Run `modinfo pnsense` to see module credits.

The packaged driver checks firmware acknowledgements for fan changes. On supported models, **Settings → Driver** also reports SYS2 and GPU2 fan speeds. See [fan controls and telemetry](docs/fan-protocol.md) for the protocol comparison, limitations and build tests.

## License

- PNSense: GPL-3.0-or-later ([LICENSE](LICENSE))
- PNSense Driver: inherited license and notices ([driver license](drivers/pnsense/LICENSE), [source provenance](drivers/pnsense/README.md))
