# OpenSense

Native C/GTK4 frontend for [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense), inspired by the classic Acer NitroSense. Unofficial, not affiliated with Acer.

## Build on Fedora

    sudo dnf install gcc gtk4-devel glib2-devel meson ninja-build pkgconf-pkg-config
    meson setup build
    meson compile -C build
    meson test -C build
    ./build/opensense

On Ubuntu/Debian use `build-essential libgtk-4-dev meson ninja-build`. On Arch use `base-devel gtk4 meson ninja`. Install with `sudo meson install -C build` (only the userspace application).

Install Linuwu-Sense separately using its upstream instructions; do not run this GUI as root. Controls are disabled when their sysfs attributes are missing or not writable. The upstream installer configures the linuwu_sense group; log out and back in after group membership changes. ACPI profile permissions depend on the installation.

## Features

- Real Acer hwmon fan RPM; automatic, maximum and independent custom fan percentages.
- Conservative custom range of 50–100%, not an assertion of a universal safe threshold.
- Firmware-exposed thermal profiles; no invented CoolBoost setting.
- CPU/GPU temperature and utilization history; missing data appears as an em dash.
- NVIDIA telemetry is opt-in via `./build/opensense --nvidia` because NVML can wake a sleeping GPU. Uses the first NVIDIA device; on systems with multiple dGPUs attribution needs validation.
- Battery and power state; available battery limiter, keyboard timeout, USB charging, LCD override and boot sound settings.
- No automatic writes at startup, no driver installation, no privileged shell or direct EC access.

The UI uses English labels matching the reference. Hardware-specific behavior is not yet validated; the source is an initial implementation, not a stable release. Acer hwmon channel ordering follows the upstream driver; unusual models need verification. RGB, battery calibration, physical hotkey integration, package builds, translation and tray are not implemented in this revision.

Run `meson test -C build` for parser and write-policy tests. These tests do not write to hardware.
