#!/usr/bin/env bash
# Exercise the installed scripts on a private filesystem with fake system tools.
set -euo pipefail
root=$(mktemp -d)
trap 'rm -rf -- "$root"' EXIT
export root
mkdir -p "$root"/{bin,usr/src,etc/{tmpfiles.d,modules-load.d,modprobe.d,udev/rules.d,systemd/system},sys/{module,class/dmi/id},lib/modules/7.3.8/build}
touch "$root/lib/modules/7.3.8/build/Makefile"
echo Acer > "$root/sys/class/dmi/id/sys_vendor"
echo 'Nitro ANV15-51' > "$root/sys/class/dmi/id/product_name"
# No production environment variable can redirect privileged operations.
for script in "$@"; do
    dst="$root/bin/$(basename "$script")"
    sed -E "s@/(sys/|etc/|run/|lib/modules/|var/lib/dkms/|usr/src/)@$root/\\1@g; s/if \\(\\( EUID != 0 \\)\\)/if false/" "$script" > "$dst"
    chmod +x "$dst"
done
export PATH="$root/bin:$PATH"
cat > "$root/bin/tool" <<'SH'
#!/usr/bin/env bash
set -eu
tool=${0##*/}
echo "$tool $*" >> "$root/calls"
case "$tool" in
    id) echo 0 ;;
    getent) grep "^$2:" "$root/group" ;;
    groupadd) echo "$2:x:950:" >> "$root/group" ;;
    groupmod) [[ ! -e "$root/groupmod-fail" ]] || exit 1; sed -i "s/^$3:/$2:/" "$root/group" ;;
    dkms)
        case "$1" in
            status) if [[ -f "$root/installed" ]]; then echo "$2, 7.3.8, x86_64: installed"; fi ;;
            install) [[ ! -e "$root/fail" ]] || exit 1; touch "$root/installed" ;;
            remove)
                if [[ $2 == opensense-linuwu-sense/* || $2 == opensense-driver/* ]]; then
                    test -f "$root/var/lib/dkms/$2/source/dkms.conf"
                    unlink "$root/var/lib/dkms/$2/source"
                    rmdir "$root/var/lib/dkms/$2"
                fi ;;
        esac ;;
    modinfo)
        if [[ ${!#} == linuwu_sense ]]; then
            [[ ${2:-} == 7.3.7 || -e "$root/manual-legacy" ]]
        else
            [[ ${2:-} != 7.3.7 && -e "$root/installed" ]]
        fi ;;
    modprobe) [[ $1 != pnsense || ! -e "$root/reject" ]] ;;
    chgrp) echo "$1" > "$root/last-group" ;;
esac
SH
chmod +x "$root/bin/tool"
for cmd in id getent groupadd groupmod usermod dkms modprobe modinfo chgrp systemctl udevadm; do
    ln -s tool "$root/bin/$cmd"
done
old="$root/var/lib/dkms/opensense-linuwu-sense/0.1.0"
mkdir -p "$old"
ln -s "$root/usr/src/opensense-linuwu-sense-0.1.0" "$old/source"
echo 'linuwu_sense:x:949:alice,bob' > "$root/group"
echo '# Linuwu-Sense sysfs permissions (managed by OpenSense)' > "$root/etc/tmpfiles.d/linuwu_sense.conf"
echo '# Managed by OpenSense for Linuwu-Sense (0664)' > "$root/etc/udev/rules.d/99-linuwu-sense.rules"
printf '# Load linuwu_sense at boot\nlinuwu_sense\n' > "$root/etc/modules-load.d/linuwu_sense.conf"
cat > "$root/etc/systemd/system/linuwu_sense.service" <<'UNIT'
[Unit]
Description=Unload linuwu_sense at shutdown

[Service]
Type=oneshot
RemainAfterExit=true
ExecStop=/sbin/rmmod linuwu_sense

[Install]
WantedBy=multi-user.target
UNIT
echo '# local policy' > "$root/etc/modprobe.d/blacklist-acer_wmi.conf"
touch "$root/fail"
if pnsense-driver-package sync; then exit 1; fi
test -L "$old/source"
test -f "$root/etc/modules-load.d/linuwu_sense.conf"
grep -q '^linuwu_sense:' "$root/group"
unlink "$root/fail"
# A second kernel without headers still needs the old boot files and module.
mkdir "$root/lib/modules/7.3.7"
pnsense-driver-package sync
test -L "$old/source"
test -f "$root/etc/modules-load.d/linuwu_sense.conf"
rmdir "$root/lib/modules/7.3.7"
pnsense-driver-package sync
grep -qx 'pnsense:x:949:alice,bob' "$root/group"
test ! -e "$old"
test ! -e "$root/usr/src/opensense-linuwu-sense-0.1.0"
test -f "$root/etc/modules-load.d/linuwu_sense.conf.pnsense-backup"
test -f "$root/etc/systemd/system/linuwu_sense.service.pnsense-backup"
grep -qx 'systemctl disable linuwu_sense.service' "$root/calls"
test -f "$root/etc/udev/rules.d/99-linuwu-sense.rules.pnsense-backup"
test -f "$root/etc/tmpfiles.d/linuwu_sense.conf.pnsense-backup"
grep -qx '# local policy' "$root/etc/modprobe.d/blacklist-acer_wmi.conf"
pnsense-driver-package sync
test "$(grep -c '^groupmod ' "$root/calls")" = 1
pnsense-driver-package remove
if grep -q '^dkms remove pnsense-driver/' "$root/calls"; then exit 1; fi
base=drivers/platform:acer-wmi/acer-wmi/nitro_sense
mkdir -p "$root/sys/module/linuwu_sense/$base"
touch "$root/sys/module/linuwu_sense/$base/fan_speed"
pnsense-driver-package activate
if grep -q '^modprobe ' "$root/calls"; then exit 1; fi
grep -qx pnsense "$root/last-group"
pnsense-helper write fan_speed 0,75
grep -qx 0,75 "$root/sys/module/linuwu_sense/$base/fan_speed"
mv "$root/sys/module/linuwu_sense" "$root/sys/module/pnsense"
pnsense-driver-package activate
pnsense-helper write fan_speed 70,0
grep -qx 70,0 "$root/sys/module/pnsense/$base/fan_speed"
test "$(stat -c %a "$root/sys/module/pnsense/$base/fan_speed")" = 664

# A separate group or independent installation must not be merged or removed.
unlink "$root/etc/tmpfiles.d/pnsense.conf"
echo 'linuwu_sense:x:951:carol' >> "$root/group"
echo '# Linuwu-Sense sysfs permissions (managed by OpenSense)' > "$root/etc/tmpfiles.d/linuwu_sense.conf"
pnsense-driver-package sync
grep -qx '# Managed by PNSense Driver (linuwu_sense)' "$root/etc/tmpfiles.d/pnsense.conf"
mkdir -p "$root/var/lib/dkms/linuwu-sense/1.0"
pnsense-driver-package sync
pnsense-driver-package activate
grep -qx linuwu_sense "$root/last-group"
grep -qx 'pnsense:x:949:alice,bob' "$root/group"
grep -qx 'linuwu_sense:x:951:carol' "$root/group"
if grep -q '^dkms remove linuwu' "$root/calls"; then exit 1; fi

# An upgrade can revisit the group's name after standalone Linuwu-Sense
# is removed. Reproduce an existing PNSense installation using the old GID.
echo 'linuwu_sense:x:949:alice,bob' > "$root/group"
expected_legacy='# Managed by PNSense Driver (linuwu_sense)'
expected_current='# Managed by PNSense Driver (pnsense)'
tmpfiles="$root/etc/tmpfiles.d/pnsense.conf"
udev="$root/etc/udev/rules.d/99-pnsense.rules"
pnsense-driver-package sync
grep -qxF "$expected_legacy" "$tmpfiles"
rmdir "$root/var/lib/dkms/linuwu-sense/"{1.0,}
touch "$root/manual-legacy"
pnsense-driver-package sync
pnsense-driver-package activate
grep -qxF "$expected_legacy" "$tmpfiles"
grep -qx 'linuwu_sense:x:949:alice,bob' "$root/group"
unlink "$root/manual-legacy"
mv "$root/sys/module/pnsense" "$root/sys/module/linuwu_sense"
pnsense-driver-package sync
pnsense-driver-package activate
grep -qxF "$expected_legacy" "$tmpfiles"
mv "$root/sys/module/linuwu_sense" "$root/sys/module/pnsense"
touch "$root/groupmod-fail"
pnsense-driver-package sync
pnsense-driver-package activate
grep -qxF "$expected_legacy" "$tmpfiles"
grep -qx linuwu_sense "$root/last-group"
unlink "$root/groupmod-fail"
# The next boot must finish migration without another package transaction.
pnsense-driver-package activate
grep -qx 'pnsense:x:949:alice,bob' "$root/group"
grep -qxF "$expected_current" "$tmpfiles"
grep -qxF "$expected_current" "$udev"
if grep -q 'root linuwu_sense' "$tmpfiles"; then exit 1; fi
pnsense-driver-package activate
grep -qx pnsense "$root/last-group"
test "$(stat -c %a "$root/sys/module/pnsense/$base/fan_speed")" = 664
mv "$root/calls" "$root/previous-calls"
pnsense-driver-package sync
if grep -Eq '^group(mod|add) ' "$root/calls"; then exit 1; fi

mv "$root/sys/module/pnsense" "$root/inactive"
mkdir "$root/sys/module/acer_wmi"
touch "$root/reject"
if pnsense-driver-package activate; then exit 1; fi
grep -qx 'modprobe acer_wmi' "$root/calls"
pnsense-driver-package remove current
grep -q '^dkms remove pnsense-driver/' "$root/calls"
test ! -e "$root/etc/udev/rules.d/99-pnsense.rules"

# Fresh packages do not implicitly enroll the user running the installer.
: > "$root/group"
pnsense-driver-package sync
grep -qx 'pnsense:x:950:' "$root/group"
if grep -q '^usermod ' "$root/calls"; then exit 1; fi

# OpenSense 0.3.0 may still be loaded after its package has been erased.
pnsense-driver-package remove current
echo 'opensense:x:943:alice,bob' > "$root/group"
mkdir -p "$root/sys/module/opensense/$base" "$root/var/lib/dkms/opensense-driver/0.2.0"
touch "$root/sys/module/opensense/$base/fan_speed"
ln -s "$root/usr/src/opensense-driver-0.2.0" "$root/var/lib/dkms/opensense-driver/0.2.0/source"
echo '# Managed by OpenSense Driver (opensense)' > "$root/etc/tmpfiles.d/opensense.conf"
echo '# Managed by OpenSense Driver (opensense)' > "$root/etc/udev/rules.d/99-opensense.rules"
mv "$root/calls" "$root/pre-upgrade-calls"
pnsense-driver-package sync
pnsense-driver-package activate
pnsense-helper write fan_speed 55,0
grep -qx 55,0 "$root/sys/module/opensense/$base/fan_speed"
grep -qx 'pnsense:x:943:alice,bob' "$root/group"
grep -qx pnsense "$root/last-group"
grep -qx 'dkms remove opensense-driver/0.2.0 --all' "$root/calls"
test -f "$root/etc/tmpfiles.d/opensense.conf.pnsense-backup"
test -f "$root/etc/udev/rules.d/99-opensense.rules.pnsense-backup"
if grep -q '^modprobe ' "$root/calls"; then exit 1; fi
pnsense-driver-package sync
test "$(grep -c '^groupmod ' "$root/calls")" = 1
# Keep both groups intact on collision. Use the previous group for permissions.
echo 'opensense:x:947:other' >> "$root/group"
echo '# Managed by OpenSense Driver (opensense)' > "$root/etc/tmpfiles.d/opensense.conf"
unlink "$tmpfiles"
pnsense-driver-package sync
pnsense-driver-package activate
grep -qx 'opensense:x:947:other' "$root/group"
grep -qx 'pnsense:x:943:alice,bob' "$root/group"
grep -qx opensense "$root/last-group"

# RPM can migrate a managed group before removing the old, inactive driver.
pnsense-driver-package remove current
mv "$root/sys/module/opensense" "$root/previous-inactive"
echo 'opensense:x:943:alice,bob' > "$root/group"
echo '# Managed by OpenSense Driver (opensense)' > "$root/etc/tmpfiles.d/opensense.conf"
pnsense-helper migrate
pnsense-driver-package sync
grep -qx 'pnsense:x:943:alice,bob' "$root/group"
grep -qxF "$expected_current" "$tmpfiles"

# Other package managers can delete the old rules while the driver is running.
pnsense-driver-package remove current
mv "$root/previous-inactive" "$root/sys/module/opensense"
echo 'opensense:x:943:alice,bob' > "$root/group"
pnsense-driver-package sync
grep -qx 'pnsense:x:943:alice,bob' "$root/group"
grep -qxF "$expected_current" "$tmpfiles"
