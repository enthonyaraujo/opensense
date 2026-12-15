project(
  'opensense',
  'c',
  version: '0.2.0',
  license: 'GPL-3.0-or-later',
  default_options: ['c_std=c17', 'warning_level=3'],
)

gtk = dependency('gtk4', version: '>=4.8')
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

c_args = [
  '-DOPENSENSE_LIBEXECDIR="@0@"'.format(libexecdir),
  '-DOPENSENSE_DATADIR="@0@"'.format(datadir / 'opensense'),
]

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
