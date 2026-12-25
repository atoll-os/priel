# SPDX-FileCopyrightText: 2026 Pascal Garber
# SPDX-License-Identifier: LGPL-2.1-or-later

priel_version_conf = configuration_data()
priel_version_conf.set('PRIEL_MAJOR_VERSION', priel_version_major)
priel_version_conf.set('PRIEL_MINOR_VERSION', priel_version_minor)
priel_version_conf.set('PRIEL_MICRO_VERSION', priel_version_micro)
priel_version_conf.set('PRIEL_VERSION', meson.project_version())

priel_version_h = configure_file(
         input: 'priel-version.h.in',
        output: 'priel-version.h',
 configuration: priel_version_conf,
)

gnome = import('gnome')

priel_headers = files(
  'priel.h',
  'priel-adaptive-pane.h',
  'priel-composer-bar.h',
  'priel-context-bin.h',
  'priel-filter-chip.h',
  'priel-keyboard-inset.h',
  'priel-macros.h',
  'priel-main.h',
  'priel-media-viewer.h',
  'priel-menu-sheet.h',
  'priel-message-entry.h',
  'priel-pinned-header.h',
  'priel-refresh-view.h',
  'priel-scroll-view.h',
  'priel-section-sheet.h',
  'priel-selection-check.h',
  'priel-selection-gesture.h',
  'priel-swipe-action.h',
  'priel-swipe-bin.h',
  'priel-text-guard.h',
  'priel-time-picker.h',
  'priel-view-pager.h',
  'priel-view-switcher-bin.h',
)

priel_sources = files(
  'priel-version.c',
  'priel-adwaita-preset.c',
  'priel-i18n.c',
  'priel-announce.c',
  'priel-adaptive-pane.c',
  'priel-composer-bar.c',
  'priel-context-bin.c',
  'priel-dialog-size.c',
  'priel-filter-chip.c',
  'priel-keyboard-inset.c',
  'priel-main.c',
  'priel-media-viewer.c',
  'priel-menu-sheet.c',
  'priel-message-entry.c',
  'priel-pinned-header.c',
  'priel-refresh-view.c',
  'priel-scroll-view.c',
  'priel-section-sheet.c',
  'priel-selection-check.c',
  'priel-selection-gesture.c',
  'priel-swipe-action.c',
  'priel-swipe-bin.c',
  'priel-text-guard.c',
  'priel-time-column.c',
  'priel-time-picker.c',
  'priel-view-pager.c',
  'priel-view-switcher-bin.c',
  'priel-stylesheet.c',
)

priel_resources = gnome.compile_resources(
  'priel-resources',
  'priel.gresource.xml',
  source_dir: '.',
  c_name: 'priel',
)

priel_deps = [ gtk_dep, adw_dep, m_dep ]
priel_c_args = [
  '-DPRIEL_COMPILATION',
  '-DPRIEL_LOCALEDIR="@0@"'.format(get_option('prefix') / get_option('localedir')),
]
# PRIEL_DEVICE_SCALE is a measurement knob: a release or minsize build never reads it.
if get_option('buildtype') not in ['release', 'minsize']
  priel_c_args += '-DPRIEL_MEASUREMENT_KNOBS'
endif
priel_inc = include_directories('.', '../behaviour')

install_headers(priel_headers, priel_version_h, subdir: 'priel-' + apiversion)

libpriel = shared_library(
  'priel-' + apiversion,
  priel_sources,
  priel_resources,
  priel_version_h,
                 version: meson.project_version(),
               soversion: soversion,
                  c_args: priel_c_args,
            dependencies: priel_deps,
     include_directories: priel_inc,
                 install: true,
   gnu_symbol_visibility: 'hidden',
               link_with: libebb,
)

libpriel_dep = declare_dependency(
              sources: priel_version_h,
         dependencies: priel_deps,
            link_with: libpriel,
  include_directories: priel_inc,
)

# The same sources as a static library, so tests can reach *-private.h and
# symbols the shared library keeps hidden. The demo links it for its states.
if get_option('tests') or get_option('examples')
  libpriel_internal = static_library(
    'priel-' + apiversion + '-internal',
    priel_sources,
    priel_resources,
    priel_version_h,
                  c_args: priel_c_args + [ '-DPRIEL_STATIC' ],
            dependencies: priel_deps,
     include_directories: priel_inc,
               link_with: libebb,
  )

  libpriel_internal_dep = declare_dependency(
                sources: priel_version_h,
           dependencies: priel_deps,
             link_whole: libpriel_internal,
    include_directories: priel_inc,
           compile_args: [ '-DPRIEL_STATIC' ],
  )
endif

if introspection
  priel_gir = gnome.generate_gir(
    libpriel,
    sources: priel_headers + [ priel_version_h ] + priel_sources,
    namespace: 'Priel',
    nsversion: apiversion,
    identifier_prefix: 'Priel',
    symbol_prefix: 'priel',
    export_packages: 'priel-' + apiversion,
    includes: [ 'Gtk-4.0', 'Adw-1' ],
    header: 'priel.h',
    install: true,
    extra_args: [ '--quiet', '--warn-all', '-DPRIEL_COMPILATION' ],
  )

  if vapi
    priel_vapi = gnome.generate_vapi('priel-' + apiversion,
      sources: priel_gir[0],
      packages: [ 'gtk4', 'libadwaita-1' ],
      install: true,
    )
  endif

  if get_option('tests')
    gjs = find_program('gjs', required: false)
    if gjs.found()
      test('gjs smoke', gjs,
        args: [ '-m', files('../tests/smoke.js') ],
        env: {
          'GI_TYPELIB_PATH': meson.current_build_dir(),
          'LD_LIBRARY_PATH': meson.current_build_dir(),
        },
        suite: 'introspection',
      )
    endif
    test('exported symbols', find_program('../dev/check-symbols.sh'),
      args: [ meson.project_build_root() ], suite: 'introspection')
    test('ts-for-gir', find_program('../dev/girs-check.sh'),
      args: [ meson.project_build_root() ], suite: 'introspection')
  endif
endif

pkg = import('pkgconfig')
pkg.generate(
  libpriel,
  name: 'priel-' + apiversion,
  description: 'Touch-first Adwaita widgets',
  requires: [ 'gtk4', 'libadwaita-1' ],
  subdirs: 'priel-' + apiversion,
)
