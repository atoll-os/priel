# SPDX-FileCopyrightText: 2026 Pascal Garber
# SPDX-License-Identifier: MIT

i18n = import('i18n')

m_dep = meson.get_compiler('c').find_library('m', required: false)

demo_c_args = [ '-DGETTEXT_PACKAGE="priel"' ]
demo_inc = include_directories('.', 'data', 'apps')

# The data set and the message row, the demo's one list.
# The states of docs/design/demo.md hold a widget at a distance, which only the private seam does.
# So the demo links the internal static library instead of the shared one, never both, and the
# installed library gains no symbol.
demo_priel_dep = libpriel_internal_dep

demo_common = static_library('demo-common',
  'demo-message.c',
  'demo-message-list.c',
  'demo-context-sheet.c',
  'data/demo-data.c',
  c_args: demo_c_args,
  dependencies: [ gtk_dep, adw_dep, demo_priel_dep ],
  include_directories: [ demo_inc, priel_inc, ebb_inc ],
)

demo_common_dep = declare_dependency(
  link_with: demo_common,
  dependencies: [ gtk_dep, adw_dep, demo_priel_dep ],
  include_directories: [ demo_inc, priel_inc, ebb_inc ],
)

desktop_file = i18n.merge_file(
  input: 'eu.jumplink.PrielDemo.desktop.in',
  output: 'eu.jumplink.PrielDemo.desktop',
  type: 'desktop',
  po_dir: '../po',
  install: true,
  install_dir: get_option('datadir') / 'applications',
)

metainfo_file = i18n.merge_file(
  input: 'eu.jumplink.PrielDemo.metainfo.xml.in',
  output: 'eu.jumplink.PrielDemo.metainfo.xml',
  po_dir: '../po',
  install: true,
  install_dir: get_option('datadir') / 'metainfo',
)

icon_dir = get_option('datadir') / 'icons' / 'hicolor'
install_data('icons/hicolor/scalable/apps/eu.jumplink.PrielDemo.svg',
  install_dir: icon_dir / 'scalable' / 'apps',
)
install_data('icons/hicolor/symbolic/apps/eu.jumplink.PrielDemo-symbolic.svg',
  install_dir: icon_dir / 'symbolic' / 'apps',
)

gnome = import('gnome')
demo_resources = gnome.compile_resources('priel-demo-resources',
  configure_file(input: 'eu.jumplink.PrielDemo.gresource.xml',
                 output: 'eu.jumplink.PrielDemo.gresource.xml', copy: true),
  source_dir: [ meson.current_source_dir(), meson.current_build_dir() ],
  dependencies: [ metainfo_file ],
)

demo_window_sources = files('apps/demo-photos.c', 'apps/demo-app-scroller.c', 'apps/demo-clock.c', 'apps/demo-adaptive-pane.c', 'apps/demo-composer.c', 'apps/demo-filter-chip.c', 'apps/demo-menu-sheet.c', 'apps/demo-messages.c', 'apps/demo-places.c', 'apps/demo-settings.c', 'demo-apps.c', 'demo-home.c', 'demo-contact.c', 'demo-contacts.c', 'demo-haptics.c', 'demo-index-strip.c', 'demo-swipe-registry.c', 'demo-large-title.c', 'priel-demo-window.c', 'priel-demo-states.c', 'priel-probe.c')

executable('priel-demo',
  'main.c',
  demo_window_sources,
  demo_resources,
  c_args: demo_c_args + [ '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"' ],
  dependencies: [ demo_common_dep, m_dep ],
  include_directories: [ demo_inc, priel_inc, ebb_inc ],
  install: true,
)

# The presets and the touches of the demo window (docs/plan/v0/p22-gallery.md): the tests build
# the demo's window from its own sources, against the internal library as every test does.
demo_test_deps = [ demo_common_dep, m_dep ]
demo_test_inc = [ demo_inc, priel_inc, ebb_inc, include_directories('../tests') ]
test('demo presets',
  executable('test-demo-presets',
    '../tests/demo-presets.c',
    demo_window_sources,
    demo_resources,
    c_args: demo_c_args,
    dependencies: demo_test_deps,
    include_directories: demo_test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)
# The Photos viewer opens from its tile and closes into it (P82).
test('demo photos viewer',
  executable('test-demo-photos-viewer',
    '../tests/demo-photos-viewer.c',
    demo_window_sources,
    demo_resources,
    c_args: demo_c_args,
    dependencies: demo_test_deps,
    include_directories: demo_test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)
# Every app fits the window's smallest size, so a phone in landscape shows a page whole.
test('demo min size',
  executable('test-demo-min-size',
    '../tests/demo-min-size.c',
    demo_window_sources,
    demo_resources,
    c_args: demo_c_args,
    dependencies: demo_test_deps,
    include_directories: demo_test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)
# The large title, the tap on the header and the index strip of Contacts (P83).
test('demo large title',
  executable('test-demo-large-title',
    '../tests/demo-large-title.c',
    demo_window_sources,
    demo_resources,
    c_args: demo_c_args,
    dependencies: demo_test_deps,
    include_directories: demo_test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)
inject = find_program('../bench/inject', required: false)
if inject.found() and find_program('python3').found()
  test('demo touches',
    executable('test-demo-touches',
      '../tests/demo-touches.c',
      demo_window_sources,
      demo_resources,
      c_args: demo_c_args + [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
      dependencies: demo_test_deps,
      include_directories: demo_test_inc,
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
  # The demo's haptic ticks: a finger makes them, a pointer, a key and a program do not (P85).
  test('demo haptics',
    executable('test-demo-haptics',
      '../tests/demo-haptics.c',
      demo_window_sources,
      demo_resources,
      c_args: demo_c_args + [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
      dependencies: demo_test_deps,
      include_directories: demo_test_inc,
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
  # The sidebar gesture in Messages: V26 to V30 and the measured motion rows (P60). The vectors
  # are in surface pixels of a phone, so it gets its own 360 x 740 headless-run.
  sidebar_gesture = executable('test-sidebar-gesture',
    '../tests/sidebar-gesture.c',
    demo_window_sources,
    demo_resources,
    c_args: demo_c_args + [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
    dependencies: demo_test_deps,
    include_directories: demo_test_inc,
  )
  test('sidebar gesture',
    find_program(meson.project_source_root() / 'dev' / 'headless-run'),
    args: [ '--size', '360x740', '--', sidebar_gesture.full_path() ],
    depends: sidebar_gesture,
    suite: 'display',
    timeout: 600,
    is_parallel: false,
  )
  # The sidebar of Messages without a touchscreen: name, state, F9, and no pointer or scroll path (P60).
  a11y_sidebar_gesture = executable('test-a11y-sidebar-gesture',
    '../tests/a11y-sidebar-gesture.c',
    demo_window_sources,
    demo_resources,
    c_args: demo_c_args + [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
    dependencies: demo_test_deps,
    include_directories: demo_test_inc,
  )
  test('a11y sidebar gesture',
    find_program(meson.project_source_root() / 'dev' / 'headless-run'),
    args: [ '--size', '360x740', '--', a11y_sidebar_gesture.full_path() ],
    depends: a11y_sidebar_gesture,
    suite: 'a11y',
    timeout: 300,
    is_parallel: false,
  )
  # A tile and a card show a press, and a press that becomes a scroll leaves nothing pressed (P82).
  test('demo tile press',
    executable('test-demo-tile-press',
      '../tests/demo-tile-press.c',
      demo_window_sources,
      demo_resources,
      c_args: demo_c_args + [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
      dependencies: demo_test_deps,
      include_directories: demo_test_inc,
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

subdir('prototypes')
