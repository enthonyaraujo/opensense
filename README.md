# OpenSense

![OpenSense dashboard](docs/images/opensense.png)

## Features

- **Linuwu-Sense Driver Integration**:
  - Upstream Linuwu-Sense pinned as a Git submodule at `drivers/Linuwu-Sense` (preserving upstream GPL-3.0 license and authorship without forking).
  - Automatic detection of notebook DMI model, running kernel, kernel headers, DKMS state, loaded module, `acer_wmi` conflict, Secure Boot / MOK signing status, sysfs interfaces, and `linuwu_sense` group permissions.
  - Detects kernel-upgrade DKMS mismatches and provides assisted Polkit-authorized installation, repair/rebuild, module loading, and clean uninstallation inside **Settings → Driver & System**.
  - The GUI never runs as root, never uses `chmod 777`, never disables Secure Boot, and never accesses the Embedded Controller directly.
- **Fan Control**:
  - Real measured CPU & GPU fan RPM from Acer `hwmon` (dynamic discovery, never hardcoded indices).
  - Auto (`0,0`), Max (`100,100`), Custom (`50–100%`), and independent per-fan Auto/Custom control, clearly distinguishing configured target `%` from measured RPM, with write confirmation and external-change synchronization.
- **CPU & GPU Monitoring**:
  - Processor identification, real-time temperature (current/min/max), utilization, frequency (MHz), and 120-sample circular history charts.
  - Integrated (Intel) and Dedicated (NVIDIA/AMD) GPU identification, frequency, and power state.
  - **Wake-safe automatic NVIDIA NVML telemetry**: automatically detects NVIDIA GPUs without requiring `--nvidia`, checks PCI runtime PM (`power/runtime_status`) before touching NVML so suspended dGPUs are never woken up. Use `--no-nvidia` to disable NVML explicitly.
- **Thermal Profiles**:
  - Dynamically reads firmware-exposed choices from both modern `/sys/class/platform-profile` (Linux 6.14+) and legacy `/sys/firmware/acpi/platform_profile`.
  - Respects AC vs. battery firmware constraints and synchronizes external changes.
- **Battery & Hardware Settings**:
  - Battery level, charging state, AC status, health %, cycle count, voltage, 80% battery limiter (`battery_limiter`), explicitly confirmed battery calibration (`battery_calibration`), USB charging cutoff (`usb_charging`), keyboard backlight timeout (`backlight_timeout`), boot animation sound (`boot_animation_sound`), and LCD override (`lcd_override`).
  - Four-zone RGB keyboard (`four_zone_mode` and `per_zone_mode`) with automatic detection of incompatible 2025+ `ENEK5130` HID keyboards.
  - Turbo hotkey state (`turbo_sense/turbo_state`) when exposed by the model.
  - GNOME physical **NitroSense key** (`XF86Launch1` / `KEY_PROG1`) shortcut integration in **Settings → Driver & System**.
  - CoolBoost is explicitly reported as unavailable when not exposed by Linuwu-Sense rather than faked.
- **Performance & Power**:
  - Non-blocking worker threads (`GTask`) keep the GTK4 main loop responsive.
  - Automatically pauses polling when minimized/hidden and handles suspend/resume via `systemd-logind` (`PrepareForSleep`).

## Installation

Download Linux (`x86_64`) packages — `.deb`, `.rpm`, `.pkg.tar.zst`, `.tar.gz` and `SHA256SUMS` — from [GitHub Releases](https://github.com/enthonyaraujo/opensense/releases).

## Clone & Build

Clone with the pinned `Linuwu-Sense` submodule:

```bash
git clone --recurse-submodules https://github.com/enthonyaraujo/opensense.git
cd opensense
```

### Dependencies

- **Fedora**:
  ```bash
  sudo dnf install gcc gtk4-devel glib2-devel meson ninja-build pkgconf-pkg-config polkit
  # Optional, required only for assisted Linuwu-Sense kernel driver builds:
  sudo dnf install dkms kernel-devel
  ```
- **Ubuntu / Debian**:
  ```bash
  sudo apt install build-essential libgtk-4-dev libglib2.0-dev meson ninja-build pkg-config policykit-1
  # Optional, for assisted driver builds:
  sudo apt install dkms linux-headers-$(uname -r)
  ```
- **Arch Linux**:
  ```bash
  sudo pacman -S base-devel gtk4 glib2 meson ninja polkit
  # Optional, for assisted driver builds:
  sudo pacman -S dkms linux-headers
  ```

### Compile, Test & Install (Userspace Only)

```bash
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
./build/opensense
```

Install the userspace application, desktop entry, icon, AppStream metadata, and bounded Polkit helper:

```bash
sudo meson install -C build
```

A plain Meson install sets up the desktop app and its Polkit helper for local development. The native distribution packages use `-Dpackage_driver=true` and include the driver setup described below.

## Installing OpenSense with Linuwu-Sense

Install the native package with your package manager (`apt install ./opensense_*.deb`, `dnf install ./opensense-*.rpm`, or `pacman -U ./opensense-*.pkg.tar.zst`). The package includes the pinned Linuwu-Sense source, registers it with DKMS, and builds the module for installed kernels with matching headers. Arch uses its native DKMS transaction hooks. OpenSense activates the driver automatically on supported Acer Nitro and Predator laptops after installation and at boot. If the replacement cannot load, the stock `acer_wmi` module is restored.

The packaged driver requires **x86-64 and Linux 6.14 or later**. The Ubuntu 24.04 package pulls in the HWE kernel and matching headers when the standard kernel is too old. Custom kernel flavors need their matching headers. If a compatible kernel was installed in the same transaction, boot it to use the new module. With Secure Boot, the system's DKMS signing key must be trusted by the firmware. OpenSense runs as a regular user and uses Polkit for hardware writes that require authorization.

On the Acer Nitro ANV15-51, OpenSense registers the Nitro key (`XF86Launch1`) at the first GNOME sign-in where it is free. The shortcut appears in GNOME's custom keyboard shortcuts and can be edited or removed there.

### Manual setup from a source checkout

1. Launch `opensense` as a regular user (never with `sudo`).
2. Open **Settings → Driver & System**.
3. Review the detected hardware, kernel headers, DKMS, `acer_wmi`, and Secure Boot status.
4. Click **Install Driver** (or **Repair / Rebuild** after a kernel update), review the exact operations listed, and authorize via Polkit.
5. Log out and log back in once so your `linuwu_sense` group membership becomes active for passwordless sysfs writes (until then, Polkit authorization can be used on demand).

### Secure Boot

OpenSense never disables Secure Boot. Native packages use the distribution’s DKMS signing configuration. For manual setup with the assisted installer, follow `drivers/Linuwu-Sense/module_signing_readme` to generate and enroll the required MOK key.

## Packaging

- **Fedora RPM**: `packaging/rpm/opensense.spec`
- **Debian / Ubuntu**: `packaging/deb/debian/`
- **Arch Linux**: `packaging/arch/PKGBUILD`

Debian package builds use the initialized Linuwu-Sense submodule. Fedora and Arch recipes fetch the same pinned revision as a build source, since GitHub's OpenSense tarball does not contain submodules. Installing the resulting binary packages does not fetch driver source.

## Testing & Verification

Run the automated test suite (parser, hardware discovery, sensor reading, command validation, permissions, missing driver, kernel mismatch, Secure Boot, unavailable sensors, and suspend/resume):

```bash
meson test -C build --print-errorlogs
```

Run memory leak verification with Valgrind:

```bash
G_SLICE=always-malloc valgrind --leak-check=full --show-leak-kinds=definite,indirect ./build/test-backend --verbose
```

## License & Attribution

- OpenSense is licensed under **GPL-3.0-or-later** (see [LICENSE](LICENSE)).
- [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense) by `0x7375646F` and contributors is licensed under **GPL-3.0** and included as an unmodified Git submodule at `drivers/Linuwu-Sense`.
