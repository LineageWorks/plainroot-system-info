project(
  'plainroot-system-info',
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
  'plainroot-system-info',
  [
    'src/network.cpp',
    'src/procfs.cpp',
    'src/sampler.cpp',
    'src/sampler_logic.cpp',
  ],
  include_directories: include_directories('include'),
  cpp_args: ['-DPLAINROOT_SYSTEM_INFO_BUILD', '-fvisibility-inlines-hidden'],
  version: meson.project_version(),
  soversion: '0',
  gnu_symbol_visibility: 'hidden',
  link_args: ['-Wl,--version-script=' +
    (meson.current_source_dir() / 'plainroot-system-info.map')],
  link_depends: files('plainroot-system-info.map'),
  install: true,
)

install_headers(
  'include/plainroot/system_info/system_info.h',
  'include/plainroot/system_info/system_info.hpp',
  subdir: 'plainroot/system_info',
)

pkg = import('pkgconfig')
pkg.generate(
  system_info_library,
  name: 'plainroot-system-info',
  description: 'Read-only Linux host CPU, memory, and network information',
  version: meson.project_version(),
  subdirs: '.',
)

system_info_tests = executable(
  'plainroot-system-info-tests',
  ['tests/system_info_test.cpp', 'src/network.cpp', 'src/procfs.cpp',
   'src/sampler_logic.cpp'],
  include_directories: include_directories('include', 'src'),
  build_by_default: get_option('build_tests'),
)
test('System information sampling and procfs parsing', system_info_tests)

system_info_c_api_test = executable(
  'plainroot-system-info-c-api-test',
  'tests/c_api_test.c',
  include_directories: include_directories('include'),
  link_with: system_info_library,
  build_by_default: get_option('build_tests'),
)
test('System information C ABI smoke test', system_info_c_api_test)

if get_option('enable_namespace_tests')
  unshare_program = find_program('unshare')
  ip_program = find_program('ip', dirs: ['/usr/sbin', '/sbin'])
  network_namespace_test = executable(
    'plainroot-system-info-network-namespace-test',
    'tests/network_namespace_test.cpp',
    dependencies: dependency('threads'),
    include_directories: include_directories('include'),
    link_with: system_info_library,
    cpp_args: [
      '-DPLAINROOT_SYSTEM_INFO_TEST_IP_PATH="' + ip_program.full_path() + '"',
    ],
    build_by_default: get_option('build_tests'),
  )
  private_namespace_args = ['--user', '--map-root-user', '--net', '--', network_namespace_test]
  private_namespace_env = ['PLAINROOT_SYSTEM_INFO_PRIVATE_NETNS_TEST=1']
  test('System information network snapshots in a worker namespace', unshare_program,
    args: private_namespace_args + ['--worker-namespace'], env: private_namespace_env, timeout: 15)
  test(
    'System information network snapshots in a private namespace',
    unshare_program,
    args: private_namespace_args,
    env: private_namespace_env,
    timeout: 15,
  )
endif
