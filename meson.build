project(
  'opensense',
  'c',
  version: '0.2.0',
  meson_version: '>=0.61',
  license: 'GPL-3.0-or-later',
  default_options: ['c_std=c17', 'warning_level=3'],
)

gtk = dependency('gtk4', version: '>=4.8').as_system('system')
glib = dependency('glib-2.0')
gio = dependency('gio-2.0')
cc = meson.get_compiler('c')
math = cc.find_library('m')
dl = cc.find_library('dl', required: false)

prefix = get_option('prefix')
bindir = prefix / get_option('bindir')
libexecdir = prefix / get_option('libexecdir')
datadir = prefix / get_option('datadir')
helper_install_path = libexecdir / 'opensense-helper'
native_driver = get_option('package_driver')
with_driver = native_driver or import('fs').exists('drivers/Linuwu-Sense/src/linuwu_sense.c')
dkms_source_dir = native_driver ? '/usr/src/opensense-driver-' + meson.project_version() : datadir / 'opensense/driver'

c_args = [
  '-DOPENSENSE_LIBEXECDIR="@0@"'.format(libexecdir),
  '-DOPENSENSE_DATADIR="@0@"'.format(datadir / 'opensense'),
]

if with_driver
  c_args += '-DOPENSENSE_DKMS_SOURCE="@0@"'.format(dkms_source_dir)
endif

backend = static_library(
  'sense',
  ['src/backend.c', 'src/driver.c'],
  c_args: c_args,
  dependencies: [glib, gio, dl],
)

executable(
  'opensense',
  ['src/main.c', 'src/settings.c', 'src/fangauge.c', 'src/chamfer.c'],
  c_args: c_args,
  link_with: backend,
  dependencies: [gtk, gio, math, dl],
  install: true,
)

executable(
  'opensense-nitro-shortcut',
  'src/nitro-shortcut.c',
  dependencies: gio,
  install: true,
  install_dir: libexecdir,
)

configure_file(
  input: 'data/opensense-nitro-shortcut.desktop.in',
  output: 'opensense-nitro-shortcut.desktop',
  configuration: {'LIBEXECDIR': libexecdir},
  install: true,
  install_dir: prefix / get_option('sysconfdir') / 'xdg/autostart',
)

t = executable(
  'test-backend',
  'tests/backend.c',
  include_directories: include_directories('src'),
  link_with: backend,
  dependencies: [glib, gio, dl],
)
test('backend', t)

install_data(
  'scripts/opensense-helper',
  install_dir: get_option('libexecdir'),
  install_mode: 'rwxr-xr-x',
)

policy_conf = configuration_data()
policy_conf.set('HELPER_PATH', helper_install_path)
configure_file(
  input: 'data/io.github.enthonyaraujo.opensense.policy.in',
  output: 'io.github.enthonyaraujo.opensense.policy',
  configuration: policy_conf,
  install: true,
  install_dir: get_option('datadir') / 'polkit-1/actions',
)

configure_file(
  input: 'data/opensense-power.service.in',
  output: 'opensense-power.service',
  configuration: {'BINDIR': bindir},
  install: true,
  install_dir: prefix / 'lib/systemd/user',
)

install_data(
  'data/io.github.enthonyaraujo.opensense.desktop',
  install_dir: get_option('datadir') / 'applications',
)
install_data(
  'data/io.github.enthonyaraujo.opensense.svg',
  install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps',
)
install_data(
  'data/io.github.enthonyaraujo.opensense.metainfo.xml',
  install_dir: get_option('datadir') / 'metainfo',
)

if with_driver
  driver_conf = configuration_data()
  driver_conf.set('VERSION', meson.project_version())
  driver_conf.set('DRIVER_SOURCE', dkms_source_dir)
  driver_conf.set('NATIVE', native_driver ? 'yes' : 'no')
  driver_conf.set('DRIVER_PACKAGE_HELPER', libexecdir / 'opensense-driver-package')

  configure_file(
    input: 'packaging/dkms/dkms.conf.in',
    output: 'dkms.conf',
    configuration: driver_conf,
    install_dir: dkms_source_dir,
  )
  install_data(
    'packaging/dkms/Makefile',
    'drivers/Linuwu-Sense/LICENSE',
    install_dir: dkms_source_dir,
  )
  # Explicit ordering and dependencies keep this reproducible across packages.
  linuwu_patches = files(
    'packaging/dkms/patches/0001-fan-ack.patch',
    'packaging/dkms/patches/0002-fan-telemetry.patch',
    'packaging/dkms/patches/0003-opensense-driver.patch',
  )
  patched_driver = custom_target(
    'opensense-driver-source',
    input: files('drivers/Linuwu-Sense/src/linuwu_sense.c') + linuwu_patches,
    output: 'opensense.c',
    command: [
      find_program('sh'), files('packaging/dkms/apply-patches.sh'),
      find_program('patch'), '@OUTPUT@', '@INPUT@',
    ],
    install: true,
    install_dir: dkms_source_dir / 'src',
  )
  fan_test_source = custom_target(
    'driver-fan-test-source',
    input: [files('tests/driver-fans.sed'), patched_driver],
    output: 'driver-fans.inc',
    command: [find_program('sed'), '-n', '-f', '@INPUT0@', '@INPUT1@'],
    capture: true,
  )
  fan_test = executable(
    'test-driver-fans', ['tests/driver-fans.c', fan_test_source],
    dependencies: glib,
    c_args: ['-Wno-unused-parameter'],
  )
  test('driver-fans', fan_test)
  driver_lifecycle = configure_file(
    input: 'scripts/opensense-driver-package.in',
    output: 'opensense-driver-package',
    configuration: driver_conf,
    install_dir: libexecdir,
    install_mode: 'rwxr-xr-x',
  )
  if native_driver
    test('driver-migration', find_program('bash'),
      args: [files('tests/driver-migration.sh'), files('scripts/opensense-helper'), driver_lifecycle])
  endif
  system_unit_dir = prefix / 'lib/systemd/system'
  configure_file(
    input: 'packaging/dkms/opensense-driver.service.in',
    output: 'opensense-driver.service',
    configuration: driver_conf,
    install_dir: system_unit_dir,
  )
  if native_driver
    install_symlink(
      'opensense-driver.service',
      pointing_to: '../opensense-driver.service',
      install_dir: system_unit_dir / 'multi-user.target.wants',
    )
  endif
  install_data(
    'packaging/dkms/opensense-driver.conf',
    install_dir: prefix / 'lib/modprobe.d',
  )
endif
