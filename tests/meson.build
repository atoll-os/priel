# SPDX-FileCopyrightText: 2026 Pascal Garber
# SPDX-License-Identifier: MIT

test_inc = [ priel_inc, ebb_inc ]

# Tests link the static library, so they reach *-private.h and hidden symbols.
test_deps = [ libpriel_internal_dep, gtk_dep, adw_dep ]

test_version = executable('test-version',
  'test-version.c',
  dependencies: test_deps,
  include_directories: test_inc,
  link_with: libebb,
)
test('version', test_version, suite: 'core')

render_lib = static_library('render-lib',
  'render-lib.c',
  dependencies: test_deps,
  include_directories: test_inc,
)

executable('render',
  'render.c',
  link_with: render_lib,
  dependencies: test_deps,
)

reftest = executable('reftest',
  'reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
)

# The runner is itself tested: one pair that must match, one that must not.
selftest_dir = meson.current_source_dir() / 'reftests' / 'selftest'
test('reftest selftest: pair passes', reftest,
  args: [ selftest_dir / 'row.ui', meson.current_build_dir() / 'row.diff.png' ],
  suite: 'visual',
)
test('reftest selftest: mismatch is detected', reftest,
  args: [ selftest_dir / 'mismatch.ui', meson.current_build_dir() / 'mismatch.diff.png' ],
  suite: 'visual',
  should_fail: true,
)

# The display tests need mutter's private compositor and a Linux input stack; the receiver
# also uses glib-unix, which Windows lacks. Off Linux they are not built, and not in `core`.
on_linux = host_machine.system() == 'linux'
if host_machine.system() != 'windows'
  executable('touch-receiver',
    'touch-receiver.c',
    dependencies: [ gtk_dep ],
  )
endif

# Proof that injected touch arrives as touch (plan P03); display tests of gestures rest on it.
inject = find_program('../bench/inject', required: false)
have_inject = on_linux and inject.found() and find_program('python3', required: false).found()
if have_inject
  test('touch injection arrives',
    find_program('python3'),
    args: [ inject.full_path(), '--self-test', meson.project_source_root() / 'bench/traces/slow-drag.trace' ],
    env: { 'PRIEL_TOUCH_RECEIVER': meson.current_build_dir() / 'touch-receiver' },
    suite: 'display',
    timeout: 120,
  )
endif

# The tracker on real widgets, fed by injected touch (plan P04).
if have_inject
  test('tracker display',
    executable('test-tracker-display',
      'tracker-display.c',
      dependencies: test_deps,
      include_directories: test_inc,
      link_with: libebb,
      c_args: [
        '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 180,
    # Fullscreen windows on the one private compositor: it must not overlap another touch test.
    is_parallel: false,
  )
endif

# Ebb's tracker against a real AdwSwipeTracker on the same injected touch (plan P05).
if have_inject
  test('conformance tracker',
    executable('test-conformance-tracker',
      [ 'conformance-tracker.c', 'adw-swipeable-fixture.c' ],
      dependencies: test_deps,
      include_directories: test_inc,
      link_with: libebb,
      c_args: [
        '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 900,
    is_parallel: false,
  )
endif

# What a stock GtkPopoverBin does for a context menu on a row (plan P17,
# docs/design/context-bin.md). One meson test per measurement; the ones marked as gaps are what
# GTK does not do, and turn red the day it does.
if have_inject
  popover_bin_audit = executable('popover-bin-audit',
    'popover-bin-audit.c',
    dependencies: test_deps,
    c_args: [
      '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
    ],
  )
  popover_bin_met = [
    '01-inputs/secondary-click',
    '01-inputs/long-press',
    '01-inputs/keyboard-focus-inside',
    '02-movement-cancels',
    '03-release/tap-activates',
    '03-release/long-press-does-not',
    '04-menu/at-press-point',
    '04-menu/configured',
    '05-keyboard-anchor/configured',
    '05-keyboard-anchor/configured-rtl',
    '10-back/alt-left-pops',
    '10-back/back-key-pops',
  ]
  popover_bin_gaps = [
    '01-inputs/keyboard-on-row',
    '04-menu/no-arrow',
    '04-menu/start-aligned',
    '05-keyboard-anchor/stock',
    '06-open-class-on-row',
    '07-row-edge',
    '08-setup-menu',
    '09-haptic',
    '10-back/alt-left-closes-menu',
    '10-back/back-key-closes-menu',
    '11-has-popup',
  ]
  foreach path : popover_bin_met + popover_bin_gaps
    test('popover-bin audit: ' + path, popover_bin_audit,
      args: [ '-p', '/popover-bin/' + path ],
      suite: 'display',
      timeout: 120,
      is_parallel: false,
      should_fail: popover_bin_gaps.contains(path),
    )
  endforeach
endif

# The demo's message row against a stock .rich-list: zero differing pixels (docs/design/demo.md).
if get_option('examples')
  message_list_dir = meson.current_source_dir() / 'reftests' / 'message-list'
  test('reftest message-list: row equals .rich-list', reftest,
    args: [ message_list_dir / 'message-list.ui', meson.current_build_dir() / 'message-list.diff.png', '800x600' ],
    suite: 'visual',
  )
endif

# PrielRefreshView in every state against its stock-widget reference (plan P21,
# docs/design/refresh-view.md "States"): exact, in LTR and RTL. The colour variants come from
# dev/variants.sh.
refresh_view_reftest = executable('refresh-view-reftest',
  'refresh-view-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
refresh_view_dir = meson.current_source_dir() / 'reftests' / 'refresh-view'
foreach state : [ 'rest', 'uncovering', 'uncovering-boxed', 'pulling', 'armed', 'refreshing',
                  'refreshing-toolbar', 'refreshing-boxed', 'refreshing-sidebar', 'refreshing-floating' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest refresh-view: ' + state + ' ' + dir, refresh_view_reftest,
      args: [ refresh_view_dir / state + '.ui', meson.current_build_dir() / 'refresh-view-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielScrollView in every state against its stock-widget reference (plan P33,
# docs/design/scroll-view.md "States"): exact, in LTR and RTL. The colour variants come from
# dev/variants.sh.
scroll_view_reftest = executable('scroll-view-reftest',
  'scroll-view-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
scroll_view_dir = meson.current_source_dir() / 'reftests' / 'scroll-view'
foreach state : [ 'rest', 'scrolled', 'end', 'displaced-top', 'displaced-bottom', 'fits' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest scroll-view: ' + state + ' ' + dir, scroll_view_reftest,
      args: [ scroll_view_dir / state + '.ui', meson.current_build_dir() / 'scroll-view-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielRefreshView on injected touch (plan P21): the arm distance, one pixel short, the list.
if have_inject
  test('refresh view display',
    executable('test-refresh-view',
      'refresh-view.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [
        '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# PrielRefreshView's motion table M1 to M20 through the test seam, and the handoff continuity.
test('refresh view motion',
  executable('test-refresh-view-motion',
    'refresh-view-motion.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielScrollView on injected touch (plan P33): the lift, the wind-up, a sideways drag, the refresh
# view around it.
if have_inject
  test('scroll view touches',
    executable('test-scroll-view-touches',
      'scroll-view-touches.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [
        '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# A window that gets shorter and taller again, for the on-screen keyboard (plan P80).
test('scroll view resize',
  executable('test-scroll-view-resize',
    'scroll-view-resize.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# A row does not light up when the touch turns into a scroll (plan P79).
if have_inject
  test('scroll view press feedback',
    executable('test-scroll-view-press-feedback',
      'scroll-view-press-feedback.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [
        '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# PrielScrollView's motion table M2 to M5 through the test seam, the rubber band at its table, and
# the content kinds.
test('scroll view',
  executable('test-scroll-view',
    'scroll-view-motion.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielRefreshView and assistive technology: busy state, announcements, labels, nothing at rest.
test('a11y refresh view',
  executable('test-a11y-refresh-view',
    'a11y-refresh-view.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# PrielScrollView and assistive technology: role, scrollbar, a foreign write, Page Down, motion.
test('a11y scroll view',
  executable('test-a11y-scroll-view',
    'a11y-scroll-view.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# PrielSwipeBin in every state against its stock-widget reference (plan P14,
# docs/design/swipe-bin.md "Every state"): exact, in LTR and RTL.
swipe_bin_reftest = executable('swipe-bin-reftest',
  'swipe-bin-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
swipe_bin_dir = meson.current_source_dir() / 'reftests' / 'swipe-bin'
foreach state : [ 'rest', 'peek-start', 'peek-end', 'below-start', 'below-end', 'armed-start', 'armed-end',
                  'exiting-start', 'exiting-end', 'collapsing', 'boxed-rest', 'boxed-below-start',
                  'boxed-below-end', 'boxed-exiting-end', 'boxed-only-exiting-end', 'plain-below-end',
                  'separate-exiting-end', 'roles' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest swipe-bin: ' + state + ' ' + dir, swipe_bin_reftest,
      args: [ swipe_bin_dir / state + '.ui', meson.current_build_dir() / 'swipe-bin-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielViewPager and PrielViewSwitcherBin in every state against its stock-widget reference
# (plan P52, docs/design/view-pager.md "Every state"): exact, in LTR and RTL.
view_pager_reftest = executable('view-pager-reftest',
  'view-pager-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
view_pager_dir = meson.current_source_dir() / 'reftests' / 'view-pager'
foreach state : [ 'rest', 'dragging', 'dragging-previous', 'landed', 'skipping', 'header-dragging',
                  'bare-dragging' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest view-pager: ' + state + ' ' + dir, view_pager_reftest,
      args: [ view_pager_dir / state + '.ui', meson.current_build_dir() / 'view-pager-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielMediaViewer in every row of its state table against its stock-widget reference
# (plan P58, docs/design/media-viewer.md "States"): exact, in LTR and RTL.
media_viewer_reftest = executable('media-viewer-reftest',
  'media-viewer-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
media_viewer_dir = meson.current_source_dir() / 'reftests' / 'media-viewer'
foreach state : [ 'rest', 'chrome-hidden', 'captioned', 'paging', 'paging-at-end', 'dragging-away', 'zoomed',
                  'zoomed-panned', 'zoom-band-min', 'zoom-band-max', 'hero' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest media-viewer: ' + state + ' ' + dir, media_viewer_reftest,
      args: [ media_viewer_dir / state + '.ui', meson.current_build_dir() / 'media-viewer-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielSwipeBin on injected touch (plan P14): the arm distance, one pixel short, the list.
if have_inject
  test('swipe bin display',
    executable('test-swipe-bin',
      'swipe-bin.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [
        '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# PrielViewPager on injected touch and mouse (plan P52): the gesture and the vectors V15, V21 to V25.
if have_inject
  test('view pager display',
    executable('test-view-pager',
      'view-pager.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [
        '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 600,
    is_parallel: false,
  )
endif

# The focus a page change moves on its own: never onto a text input after touch, GTK's after a key (P81).
if have_inject
  test('view pager focus',
    executable('test-view-pager-focus',
      'view-pager-focus.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# PrielSwipeBin's motion table M1 to M16 through the test seam (plan P14).
test('swipe bin motion',
  executable('test-swipe-bin-motion',
    'swipe-bin-motion.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# The flush-rows hosts of docs/design/swipe-bin.md measured: a navigation sidebar's row.
test('swipe bin hosting',
  executable('test-swipe-bin-hosting',
    'swipe-bin-hosting.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 120,
  is_parallel: false,
)

# The row's second strip (docs/design/sidebar-gesture.md): the split view's show strip is not the row's.
test('swipe bin second strip',
  executable('test-swipe-bin-second-strip',
    'swipe-bin-second-strip.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 120,
  is_parallel: false,
)

# PrielViewPager's motion table M1 to M14 through the test seam (plan P52).
test('view pager motion',
  executable('test-view-pager-motion',
    'view-pager-motion.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# The refresh view's pointer path on injected wheel, two-finger scroll and mouse drags (plan P63).
if have_inject
  test('refresh view pointer',
    executable('test-refresh-view-pointer',
      'refresh-view-pointer.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
    ),
    suite: 'display',
    timeout: 600,
    is_parallel: false,
  )
endif

# allow-mouse-drag on the bin and the refresh view (plan P22).
test('mouse drag',
  executable('test-mouse-drag',
    'mouse-drag.c',
    dependencies: test_deps,
    include_directories: test_inc,
    c_args: [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielSwipeBin and assistive technology: role, menu, actions, announcements, the icon at large text.
test('a11y swipe bin',
  executable('test-a11y-swipe-bin',
    'a11y-swipe-bin.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

test('a11y view pager',
  executable('test-a11y-view-pager',
    'a11y-view-pager.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# PrielMediaViewer: the motion table M1 to M20 through the seam, and its accessibility (plan P58).
test('media viewer',
  executable('test-media-viewer',
    'media-viewer.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 120,
  is_parallel: false,
)

test('media viewer motion',
  executable('test-media-viewer-motion',
    'media-viewer-motion.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

test('a11y media viewer',
  executable('test-a11y-media-viewer',
    'a11y-media-viewer.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# PrielMediaViewer on injected touch and touchpad: V50 to V55 and the three extra cases (plan P58).
if have_inject
  test('media viewer display',
    executable('test-media-viewer-display',
      'media-viewer-display.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [
        '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
        '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
      ],
    ),
    suite: 'display',
    timeout: 600,
    is_parallel: false,
  )
endif

# PrielContextBin on a list row through injected input (plan P18, docs/design/context-bin.md).
# One meson test per case, as the audit: a second popup in the same client after a navigation
# pop takes mutter 51.1 down (meta_wayland_xdg_popup_apply_state).
if have_inject
  context_bin_display = executable('test-context-bin',
    'context-bin.c',
    dependencies: test_deps,
    include_directories: test_inc,
    c_args: [
      '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
    ],
  )
  foreach path : [ 'inputs', 'scroll-opens-nothing', 'release-activates-nothing', 'tap-activates',
                   'setup-moment', 'setup-drops-menu', 'at-press-point', 'row-edge', 'no-menu',
                   'model-changes',
                   'anchor/ltr', 'anchor/rtl', 'back/alt-left', 'back/back-key', 'back/alt-right-rtl' ]
    test('context bin: ' + path, context_bin_display,
      args: [ '-p', '/context-bin/' + path ],
      suite: 'display',
      timeout: 120,
      is_parallel: false,
    )
  endforeach
endif

# PrielContextBin in every state against its stock-widget reference (plan P18,
# docs/design/context-bin.md "States"): exact, in LTR and RTL. The colour variants come from
# dev/variants.sh.
context_bin_reftest = executable('context-bin-reftest',
  'context-bin-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
context_bin_dir = meson.current_source_dir() / 'reftests' / 'context-bin'
foreach state : [ 'rest', 'pressed', 'menu-open' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest context-bin: ' + state + ' ' + dir, context_bin_reftest,
      args: [ context_bin_dir / state + '.ui', meson.current_build_dir() / 'context-bin-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielContextBin and assistive technology: role, has-popup on the row, nothing claimed without a menu.
test('a11y context bin',
  executable('test-a11y-context-bin',
    'a11y-context-bin.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# Form 2 of docs/design/context-bin.md: the swipe bin's rest rows with a context bin between row
# and swipe bin render pixel for pixel like the swipe bin's own reference.
foreach dir : [ 'ltr', 'rtl' ]
  test('reftest context-bin: form2-rest ' + dir, context_bin_reftest,
    args: [ context_bin_dir / 'form2-rest.ui', meson.current_build_dir() / 'context-bin-form2-rest-' + dir + '.diff.png', dir ],
    suite: 'visual',
    is_parallel: false,
  )
endforeach

# PrielSelectionGesture and PrielSelectionCheck on both lists (plan P54, docs/design/selection-mode.md).
test('selection mode',
  executable('test-selection-mode',
    'selection-mode.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

test('a11y selection mode',
  executable('test-a11y-selection-mode',
    'a11y-selection-mode.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

test('selection mode motion',
  executable('test-selection-mode-motion',
    'selection-mode-motion.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielSelectionGesture and PrielSelectionCheck in every state against its stock-widget reference
# (plan P54, docs/design/selection-mode.md "States"): exact, in LTR and RTL.
selection_mode_reftest = executable('selection-mode-reftest',
  'selection-mode-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
selection_mode_dir = meson.current_source_dir() / 'reftests' / 'selection-mode'
foreach state : [ 'rest', 'pressed', 'entered', 'selected', 'empty', 'range', 'all', 'boxed-rest',
                  'boxed-selected', 'plain-rest', 'plain-selected', 'list-view-selected' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest selection-mode: ' + state + ' ' + dir, selection_mode_reftest,
      args: [ selection_mode_dir / state + '.ui', meson.current_build_dir() / 'selection-mode-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielSelectionGesture on injected touch (plan P54): the display cases of the brief and the
# vector rows V37 to V42, one meson test per case (a second popup in one client takes mutter 51.1
# down).
if have_inject
  selection_mode_display = executable('test-selection-mode-display',
    'selection-mode-display.c',
    dependencies: test_deps,
    include_directories: test_inc,
    c_args: [
      '-DTRACE_DIR="' + meson.project_source_root() / 'bench' / 'traces' + '"',
      '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
    ],
  )
  foreach path : [ 'long-press-opens/box', 'long-press-opens/view', 'scroll-opens-nothing/box',
                   'scroll-opens-nothing/view', 'drag-selects/box', 'drag-selects/view',
                   'release-activates-nothing/box', 'release-activates-nothing/view',
                   'tap-outside-activates/box', 'tap-outside-activates/view', 'escape-leaves/box',
                   'escape-leaves/view', 'second-finger/box', 'second-finger/view', 'button-in-row',
                   'v41-scroll-in-mode/box', 'v41-scroll-in-mode/view', 'v42-context-bin',
                   'v37-ebb-long-press', 'v38-beside-control', 'swipe-bin-drift' ]
    test('selection mode display: ' + path, selection_mode_display,
      args: [ '-p', '/selection-mode-display/' + path ],
      suite: 'display',
      timeout: 120,
      is_parallel: false,
    )
  endforeach
endif

# The whole keyboard path of PrielSelectionGesture on both lists, with injected keys (plan P54).
if have_inject
  selection_keys = executable('test-a11y-selection-keys',
    'a11y-selection-keys.c',
    dependencies: test_deps,
    include_directories: test_inc,
    c_args: [
      '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"',
    ],
  )
  foreach path : [ 'box', 'view', 'moving/box', 'moving/view', 'no-anchor/box', 'no-anchor/view',
                   'new-anchor/box', 'new-anchor/view', 'controls/box', 'controls/view' ]
    test('a11y selection keys: ' + path, selection_keys,
      args: [ '-p', '/a11y-selection-keys/' + path ],
      suite: 'display',
      timeout: 120,
      is_parallel: false,
    )
  endforeach
endif

# PrielPinnedHeader in every built state against its stock-widget reference (plan P56,
# docs/design/pinned-header.md "States"): exact, in LTR and RTL. The colour variants come from
# dev/variants.sh. The boxed- states are look only and have no widget.
pinned_header_reftest = executable('pinned-header-reftest',
  'pinned-header-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
pinned_header_dir = meson.current_source_dir() / 'reftests' / 'pinned-header'
foreach state : [ 'rest', 'pinned', 'handover', 'plain', 'sidebar', 'refresh-gap', 'displaced-top',
                  'displaced-end' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest pinned-header: ' + state + ' ' + dir, pinned_header_reftest,
      args: [ pinned_header_dir / state + '.ui', meson.current_build_dir() / 'pinned-header-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielPinnedHeader's motion table H1 to H12 through the test seam (plan P56).
test('pinned header motion',
  executable('test-pinned-header-motion',
    'pinned-header-motion.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

test('a11y pinned header',
  executable('test-a11y-pinned-header',
    'a11y-pinned-header.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# PrielComposerBar and PrielMessageEntry in every state against their stock-widget reference (plan
# P42, docs/design/composer.md "States"): exact, in LTR and RTL. The colour variants come from
# dev/variants.sh.
composer_reftest = executable('composer-reftest',
  'composer-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
composer_dir = meson.current_source_dir() / 'reftests' / 'composer'
foreach state : [ 'empty', 'one-line', 'grown', 'capped', 'focused', 'other-action', 'status', 'slots', 'insensitive', 'entry-empty', 'entry-grown' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest composer: ' + state + ' ' + dir, composer_reftest,
      args: [ composer_dir / state + '.ui', meson.current_build_dir() / 'composer-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# The key table, the submittable text and the height range of docs/design/composer.md as vectors.
test('composer rules',
  executable('test-composer-rules',
    'composer-rules.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'core',
  timeout: 120,
  is_parallel: false,
)

# What the entry and the bar do with those rules; builds widgets, so it runs with a display.
test('composer widgets',
  executable('test-composer-widgets',
    'composer-widgets.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 120,
  is_parallel: false,
)

# The composer's geometry table of docs/design/composer.md, measured at 100 % and 200 % text.
test('composer geometry',
  executable('test-composer-geometry',
    'composer-geometry.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielComposerBar and PrielMessageEntry and assistive technology.
test('a11y composer',
  executable('test-a11y-composer',
    'a11y-composer.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# PrielFilterChip in every state against its stock-widget reference (plan P88,
# docs/design/filter-chip.md "States"): exact, in LTR and RTL.
filter_chip_reftest = executable('filter-chip-reftest',
  'filter-chip-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
filter_chip_dir = meson.current_source_dir() / 'reftests' / 'filter-chip'
foreach state : [ 'unselected', 'selected', 'removable', 'selected-removable', 'selected-focused', 'insensitive', 'long', 'row' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest filter-chip: ' + state + ' ' + dir, filter_chip_reftest,
      args: [ filter_chip_dir / state + '.ui', meson.current_build_dir() / 'filter-chip-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# PrielAdaptivePane inline against its reference. The dialog and the sheet are an AdwDialog in the
# widget and in any reference, so they are held by the measuring test (docs/design/adaptive-pane.md).
adaptive_pane_reftest = executable('adaptive-pane-reftest',
  'adaptive-pane-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
adaptive_pane_dir = meson.current_source_dir() / 'reftests' / 'adaptive-pane'
foreach state : [ 'closed', 'inline', 'inline-long' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest adaptive-pane: ' + state + ' ' + dir, adaptive_pane_reftest,
      args: [ adaptive_pane_dir / state + '.ui', meson.current_build_dir() / 'adaptive-pane-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# The four states of docs/design/sidebar-gesture.md against their references, at 360 x 740 in
# LTR and RTL (the variants come from dev/variants.sh). half-open holds a finger through
# bench/inject and tolerates one level per channel; the other three compare exactly.
if have_inject
  sidebar_gesture_reftest = executable('sidebar-gesture-reftest',
    'sidebar-gesture-reftest.c',
    link_with: render_lib,
    c_args: [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
    dependencies: test_deps,
    include_directories: test_inc,
  )
  sidebar_gesture_dir = meson.current_source_dir() / 'reftests' / 'sidebar-gesture'
  foreach state : [ 'closed', 'open', 'docked', 'half-open' ]
    foreach dir : [ 'ltr', 'rtl' ]
      held = state == 'half-open'
      test_ui = sidebar_gesture_dir / (held ? 'closed' : state) + '.ref.ui'
      test('reftest sidebar-gesture: ' + state + ' ' + dir,
        find_program(meson.project_source_root() / 'dev' / 'headless-run'),
        args: [ '--size', '360x740', '--', sidebar_gesture_reftest.full_path(),
                test_ui, sidebar_gesture_dir / state + '.ref.ui',
                meson.current_build_dir() / 'sidebar-gesture-' + state + '-' + dir + '.diff.png', dir ] + (held ? [ 'held' ] : []),
        depends: sidebar_gesture_reftest,
        suite: 'visual',
        timeout: 120,
        is_parallel: false,
      )
    endforeach
  endforeach
endif

# The key table of docs/design/filter-chip.md as vectors.
test('filter-chip rules',
  executable('test-filter-chip-rules',
    'filter-chip-rules.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'core',
  timeout: 120,
  is_parallel: false,
)

# The chip's keys and signal.
test('filter-chip keys',
  executable('test-filter-chip-keys',
    'filter-chip-keys.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# The chip's geometry table of docs/design/filter-chip.md, at 100 % and 200 % text and in RTL.
test('filter-chip geometry',
  executable('test-filter-chip-geometry',
    'filter-chip-geometry.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielFilterChip and assistive technology.
test('a11y filter-chip',
  executable('test-a11y-filter-chip',
    'a11y-filter-chip.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# The size classes and presentations of docs/design/adaptive-pane.md as vectors.
test('adaptive-pane rules',
  executable('test-adaptive-pane-rules',
    'adaptive-pane-rules.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'core',
  timeout: 120,
  is_parallel: false,
)

# The pane's geometry table of docs/design/adaptive-pane.md, and the crossing of its breakpoints
# while open: the focus, the `closed` signal, the empty dialog frame, the first inline open.
adaptive_pane_display = executable('test-adaptive-pane-display',
  'adaptive-pane-display.c',
  dependencies: test_deps,
  include_directories: test_inc,
)
test('adaptive-pane display', adaptive_pane_display,
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# The inline row at 200 % text needs a window 2048 px wide, wider than headless-run's default
# monitor: this one case gets its own, nested headless-run with a wider one.
if on_linux
  test('adaptive-pane display: 200 % inline',
    find_program(meson.project_source_root() / 'dev' / 'headless-run'),
    args: [ '--size', '2560x1440', '--', adaptive_pane_display.full_path(), '-p', '/adaptive-pane-display/200-inline' ],
    depends: adaptive_pane_display,
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# PrielAdaptivePane as a popover: opening, closing, and crossing to the sheet with its state.
test('adaptive-pane popover',
  executable('test-pane-popover',
    'pane-popover.c',
    dependencies: test_deps,
    include_directories: test_inc,
    c_args: have_inject ? [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ] : [],
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielAdaptivePane and assistive technology.
test('a11y adaptive-pane',
  executable('test-a11y-adaptive-pane',
    'a11y-adaptive-pane.c',
    dependencies: test_deps,
    include_directories: test_inc,
    c_args: have_inject ? [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ] : [],
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# priel_text_guard_attach: the public wrapper of EbbTextGuard with its long-press path.
test('text guard attach',
  executable('test-text-guard-attach',
    'text-guard-attach.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielKeyboardInset's curve and state machine, fed by hand (docs/design/keyboard-inset.md).
test('keyboard inset',
  executable('test-keyboard-inset',
    'keyboard-inset.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'core',
  timeout: 120,
)

if on_linux
  # Against a fake vibeos.Shell on a private bus: no shell, overlap only, motion. Needs dbus-daemon.
  test('keyboard inset bus',
    executable('test-keyboard-inset-bus',
      'keyboard-inset-bus.c',
      dependencies: test_deps,
      include_directories: test_inc,
    ),
    suite: 'core',
    timeout: 120,
    is_parallel: false,
  )
endif

# The transform on the frame clock, the one relayout per slide and the scroller's anchor.
test('keyboard inset display',
  executable('test-keyboard-inset-display',
    'keyboard-inset-display.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# The Vala bindings, against the library as an app uses it.
if vapi and add_languages('vala', required: get_option('vapi'), native: false)
  vala_smoke = executable('vala-smoke', 'smoke.vala',
    dependencies: [ priel_vapi, libpriel_dep, gtk_dep, adw_dep ],
    # What valac writes is not held to the library's warnings.
    c_args: [ '-w' ],
  )
  test('vala smoke', vala_smoke, suite: 'introspection')
endif

# The values and the typing table of docs/design/time-picker.md as vectors.
test('time-picker rules',
  executable('test-time-picker-rules',
    'time-picker-rules.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'core',
  timeout: 120,
  is_parallel: false,
)

# PrielTimePicker against its stock-widget reference, one .ui pair per state
# (docs/design/time-picker.md "States"): exact, in LTR and RTL.
time_picker_reftest = executable('time-picker-reftest',
  'time-picker-reftest.c',
  link_with: render_lib,
  dependencies: test_deps,
  include_directories: test_inc,
)
time_picker_dir = meson.current_source_dir() / 'reftests' / 'time-picker'
foreach state : [ 'time', 'twelve-hour', 'duration', 'focused' ]
  foreach dir : [ 'ltr', 'rtl' ]
    test('reftest time-picker: ' + state + ' ' + dir, time_picker_reftest,
      args: [ time_picker_dir / state + '.ui', meson.current_build_dir() / 'time-picker-' + state + '-' + dir + '.diff.png', dir ],
      suite: 'visual',
      is_parallel: false,
    )
  endforeach
endforeach

# Its keys, typing, values and geometry.
test('time-picker',
  executable('test-time-picker',
    'time-picker.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# What it tells the input method.
test('time-picker input',
  executable('test-time-picker-input',
    'time-picker-input.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# Its numbers under a finger.
if have_inject
  test('time-picker touch',
    executable('test-time-picker-touch',
      'time-picker-touch.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# PrielTimePicker and assistive technology.
test('a11y time-picker',
  executable('test-a11y-time-picker',
    'a11y-time-picker.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# PrielMenuSheet: what a menu becomes, and when its actions run.
test('menu-sheet',
  executable('test-menu-sheet',
    'menu-sheet.c',
    dependencies: test_deps,
    include_directories: test_inc,
    c_args: have_inject ? [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ] : [],
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# PrielSectionSheet: its keys, and where a choice takes the list and the focus.
test('section-sheet',
  executable('test-section-sheet',
    'section-sheet.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'display',
  timeout: 300,
  is_parallel: false,
)

# What a swipe on the content of a sheet does: scroll it, or close the sheet.
if have_inject
  test('sheet-swipe',
    executable('test-sheet-swipe',
      'sheet-swipe.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# A swipe on a row of a PrielSwipeBin is never a tap, also towards a side without an action.
if have_inject
  test('swipe-bin tap',
    executable('test-swipe-bin-tap',
      'swipe-bin-tap.c',
      dependencies: test_deps,
      include_directories: test_inc,
      c_args: [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
    ),
    suite: 'display',
    timeout: 300,
    is_parallel: false,
  )
endif

# PrielMenuSheet and assistive technology.
test('a11y menu-sheet',
  executable('test-a11y-menu-sheet',
    'a11y-menu-sheet.c',
    dependencies: test_deps,
    include_directories: test_inc,
  ),
  suite: 'a11y',
  timeout: 300,
  is_parallel: false,
)

# `.priel-touch`: the buttons of a header bar have 44 px for a finger and look like the stock ones.
touch_targets = executable('test-touch-targets',
  'touch-targets.c',
  dependencies: test_deps,
  include_directories: test_inc,
)
foreach name, env : {
  'ltr': {},
  'rtl': { 'TOUCH_TARGETS_RTL': '1' },
  'ltr high contrast': { 'ADW_DEBUG_HIGH_CONTRAST': '1' },
  'rtl high contrast': { 'ADW_DEBUG_HIGH_CONTRAST': '1', 'TOUCH_TARGETS_RTL': '1' },
}
  test('touch-targets ' + name, touch_targets,
    env: env,
    suite: 'display',
    is_parallel: false,
  )
endforeach

# PrielContextBin:sheet. One meson test per case, as "context bin" above.
if have_inject
  context_bin_sheet = executable('test-context-bin-sheet',
    'context-bin-sheet.c',
    dependencies: test_deps,
    include_directories: test_inc,
    c_args: [ '-DINJECT_PROGRAM="' + meson.project_source_root() / 'bench' / 'inject' + '"' ],
  )
  foreach path : [ 'long-press', 'button-by-finger', 'button-by-mouse', 'secondary-click', 'menu-key', 'off',
                   'row-removed', 'menu-gone', 'empty-at-setup', 'window-goes' ]
    test('context-bin sheet: ' + path, context_bin_sheet,
      args: [ '-p', '/context-bin-sheet/' + path ],
      suite: 'display',
      is_parallel: false,
    )
  endforeach
endif
