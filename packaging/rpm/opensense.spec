Name:           opensense
Version:        0.3.0
Release:        1%{?dist}
Summary:        Native GTK4 hardware monitor and control frontend for Acer laptops

License:        GPL-3.0-or-later AND GPL-3.0-only
URL:            https://github.com/enthonyaraujo/opensense
Source0:        %{name}-%{version}.tar.gz
ExclusiveArch:  x86_64

BuildRequires:  gcc
BuildRequires:  meson >= 0.61
BuildRequires:  ninja-build
BuildRequires:  pkgconfig(gtk4) >= 4.8
BuildRequires:  pkgconfig(glib-2.0)
BuildRequires:  pkgconfig(gio-2.0)
BuildRequires:  desktop-file-utils
BuildRequires:  appstream

Requires:       gtk4 >= 4.8
Requires:       polkit
Requires:       dkms, gcc, make, kmod, shadow-utils
Recommends:     kernel-devel-matched

%description
OpenSense is a native C and GTK4 desktop application inspired by Acer NitroSense,
providing hardware monitoring and control on Linux via OpenSense Driver, based on Linuwu-Sense.

This package includes the OpenSense Driver source and builds the module through
DKMS during installation when matching kernel headers exist.

%prep
%autosetup

%build
%meson -Dpackage_driver=true
%meson_build

%install
%meson_install

%check
%meson_test
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.enthonyaraujo.opensense.desktop
appstreamcli validate --no-net %{buildroot}%{_datadir}/metainfo/io.github.enthonyaraujo.opensense.metainfo.xml

%posttrans
%{_libexecdir}/opensense-driver-package sync || :
%{_libexecdir}/opensense-driver-package start || :

%preun
if [ "$1" -eq 0 ]; then
    %{_libexecdir}/opensense-driver-package remove current || :
fi

%files
%license LICENSE
%doc README.md
%{_bindir}/opensense
%{_libexecdir}/opensense-helper
%{_libexecdir}/opensense-gpu
%{_libexecdir}/opensense-nitro-shortcut
%{_sysconfdir}/xdg/autostart/opensense-nitro-shortcut.desktop
%{_libexecdir}/opensense-driver-package
%{_prefix}/src/opensense-driver-*
%{_prefix}/lib/modprobe.d/opensense-driver.conf
%{_prefix}/lib/systemd/system/opensense-driver.service
%{_prefix}/lib/systemd/system/opensense-gpu.service
%{_prefix}/lib/systemd/system/multi-user.target.wants/opensense-driver.service
%{_datadir}/applications/io.github.enthonyaraujo.opensense.desktop
%{_datadir}/icons/hicolor/scalable/apps/io.github.enthonyaraujo.opensense.svg
%{_datadir}/metainfo/io.github.enthonyaraujo.opensense.metainfo.xml
%{_datadir}/polkit-1/actions/io.github.enthonyaraujo.opensense.policy
%{_prefix}/lib/systemd/user/opensense-power.service

%changelog
* Thu Dec 17 2026 Enthony Araujo <enthonyaraujo@users.noreply.github.com> - 0.3.0-1
- Ship the integrated OpenSense Driver source and finish the permissions group migration.

* Thu Dec 17 2026 Enthony Araujo <enthonyaraujo@users.noreply.github.com> - 0.2.0-3
- Migrate packaged installations to OpenSense Driver.

* Tue Dec 15 2026 Enthony Araujo <enthonyaraujo@users.noreply.github.com> - 0.2.0-2
- Install the Linuwu-Sense DKMS module with OpenSense.

* Tue Dec 15 2026 Enthony Araujo <enthonyaraujo@users.noreply.github.com> - 0.2.0-1
- Complete Linuwu-Sense integration, async worker threads, wake-safe NVIDIA detection,
  modern and legacy platform-profile support, RGB controls, and Polkit helper.
