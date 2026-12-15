Name:           opensense
Version:        0.2.0
Release:        1%{?dist}
Summary:        Native GTK4 hardware monitor and control frontend for Acer laptops

License:        GPL-3.0-or-later
URL:            https://github.com/enthonyaraujo/opensense
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  gcc
BuildRequires:  meson >= 0.60
BuildRequires:  ninja-build
BuildRequires:  pkgconfig(gtk4) >= 4.8
BuildRequires:  pkgconfig(glib-2.0)
BuildRequires:  pkgconfig(gio-2.0)
BuildRequires:  desktop-file-utils
BuildRequires:  appstream

Requires:       gtk4 >= 4.8
Requires:       polkit
Recommends:     dkms
Recommends:     kernel-devel

%description
OpenSense is a native C and GTK4 desktop application inspired by Acer NitroSense,
providing hardware monitoring and control on Linux via the Linuwu-Sense kernel driver.

This package installs only the userspace desktop application and its bounded Polkit
helper. It does not silently build or install kernel modules during package installation.

%prep
%autosetup

%build
%meson
%meson_build

%install
%meson_install

%check
%meson_test
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.enthonyaraujo.opensense.desktop
appstreamcli validate --no-net %{buildroot}%{_datadir}/metainfo/io.github.enthonyaraujo.opensense.metainfo.xml

%files
%license LICENSE
%doc README.md
%{_bindir}/opensense
%{_libexecdir}/opensense-helper
%{_datadir}/applications/io.github.enthonyaraujo.opensense.desktop
%{_datadir}/icons/hicolor/scalable/apps/io.github.enthonyaraujo.opensense.svg
%{_datadir}/metainfo/io.github.enthonyaraujo.opensense.metainfo.xml
%{_datadir}/polkit-1/actions/io.github.enthonyaraujo.opensense.policy
%{_prefix}/lib/systemd/user/opensense-power.service

%changelog
* Tue Dec 15 2026 Enthony Araujo <enthonyaraujo@users.noreply.github.com> - 0.2.0-1
- Complete Linuwu-Sense integration, async worker threads, wake-safe NVIDIA detection,
  modern and legacy platform-profile support, RGB controls, and Polkit helper.
