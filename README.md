# OpenSense

Native C and GTK4 desktop frontend for [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense), inspired by the classic Acer NitroSense. Unofficial and not affiliated with Acer.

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

> **Note:** Installing the OpenSense application package (`.rpm`, `.deb`, `PKGBUILD`, or `meson install`) installs **only** the userspace GUI and its Polkit helper. It never silently compiles or loads a kernel module.

## Setting Up Linuwu-Sense

1. Launch `opensense` as a regular user (never with `sudo`).
2. Open **Settings → Driver & System**.
3. Review the detected hardware, kernel headers, DKMS, `acer_wmi`, and Secure Boot status.
4. Click **Install Driver** (or **Repair / Rebuild** after a kernel update), review the exact operations listed, and authorize via Polkit.
5. Log out and log back in once so your `linuwu_sense` group membership becomes active for passwordless sysfs writes (until then, Polkit authorization can be used on demand).

### Secure Boot

OpenSense never disables Secure Boot. If Secure Boot is enabled, generate and enroll a MOK keypair under `~/module-signing/MOK.{priv,der}` following `drivers/Linuwu-Sense/module_signing_readme` before installing the driver.

## Packaging

- **Fedora RPM**: `packaging/rpm/opensense.spec`
- **Debian / Ubuntu**: `packaging/deb/debian/`
- **Arch Linux**: `packaging/arch/PKGBUILD`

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
