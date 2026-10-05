project(
  'lattice-system-info',
  ['c', 'cpp'],
  version: '0.1.0',
  license: 'LGPL-3.0-or-later',
  license_files: ['LICENSE', 'COPYING'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
    'default_library=shared',
  ],
)

system_info_library = library(
  'lattice-system-info',
  ['src/procfs.cpp', 'src/sampler.cpp'],
  include_directories: include_directories('include'),
  cpp_args: ['-DLATTICE_SYSTEM_INFO_BUILD', '-fvisibility-inlines-hidden'],
  version: meson.project_version(),
  soversion: '0',
  gnu_symbol_visibility: 'hidden',
  link_args: ['-Wl,--version-script=' +
    (meson.current_source_dir() / 'lattice-system-info.map')],
  link_depends: files('lattice-system-info.map'),
  install: true,
)

install_headers(
  'include/lattice/system_info/system_info.h',
  'include/lattice/system_info/system_info.hpp',
  subdir: 'lattice/system_info',
)

pkg = import('pkgconfig')
pkg.generate(
  system_info_library,
  name: 'lattice-system-info',
  description: 'Read-only Linux host CPU and memory information',
  version: meson.project_version(),
  subdirs: '.',
)
