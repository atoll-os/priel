# The Adwaita vocabulary, measured

The authority for every spec in `docs/design/` and every review. Read on 2026-11-24 from
libadwaita's source (`1.10.alpha.1`, commit `42f647ff`), the stylesheet inside the installed
`libadwaita-1.so.0` (1.10.0), GTK's source (4.23.2) and the installed GTK 4.24.1 headers. A value
that is not in this file is not in the vocabulary: add it here with its source line before a spec
uses it, never in the spec alone.

## Springs (`adw_spring_params_new (damping_ratio, mass, stiffness)`)

| Use | Params | Notes |
|---|---|---|
| Navigation (`adw-navigation-view.c`) | 1, 1, 1000 | critically damped. `clamp` is TRUE when popping and on a cancelled push: libadwaita clamps wherever an overshoot would show something that is not there |
| Height of a sheet or dialog that changes (`priel-dialog-size.c`) | 1, 1, 1000 | the navigation spring again, clamped, so that the height arrives with the page. Animated in pixels with epsilon 0.5 |
| Carousel, overlay split view | 1, 0.5, 500 | same dynamics; carousel clamps |
| Bottom sheet (`adw-bottom-sheet.c`) | 0.8, 1, 400 | damping 1.0 under reduced motion, epsilon 0.0001 |
| Floating sheet (dialogs) | 0.62, 1, 500 | private to dialogs, not for Priel |

The initial velocity is the release velocity. `adw_spring_animation_get_velocity` and
`_calculate_value` / `_calculate_velocity` are public, so a running settle can be caught and tested.

*Measured* for P13 (1, 1, 1000, clamp TRUE, default epsilon 0.001,
`adw_spring_animation_get_estimated_duration`): a settle over 0..1 progress of a 360 px row takes
189 ms from 20 px to rest, 268 ms from 180 px and 292 ms from 359 px. The same settles in pixels
report 426 to 494 ms, because the epsilon is then a thousandth of a pixel, while the rounded value
is at its target after 209 to 281 ms. Animate progress when something waits for `done`, as
`AdwNavigationView` does (`adw-navigation-view.c:2151`).

## Timed transitions

- `cubic-bezier(0.25, 0.46, 0.45, 0.94)` over 200 ms — the stylesheet's `$ease-out-quad`,
  `ADW_EASE_OUT_QUAD` in C. **155 uses** in the installed stylesheet: rows (`$row_transition`),
  buttons, focus rings. This is "the 200 ms state change".
- `200ms ease-out` — 18 uses, the backdrop (unfocused window) transition only.
- 200 ms `ADW_EASE` — a tab opening, closing or resizing in `adw-tab-box.c`: the precedent for an
  item entering or leaving a strip while its neighbours close the gap. Reorder is 250 ms.
- Toast: show and hide 300 ms, replace 500 ms, default timeout 5 s (`adw-toast-overlay.c`).
- `GtkRevealer` defaults to 250 ms (GTK's value; `AdwExpanderRow` uses it for slide-up).

## Swipe tracker (`adw-swipe-tracker.c`)

- Drag threshold 16 px, Euclidean. Axis: the first movement's dominant axis decides; there is no
  angle parameter. Scroll events need `|delta| ≥ 1.2 × |cross delta|`.
- Velocity is the **mean** over a 150 ms history (sum of the deltas after the first sample over
  the time span). It is not a least-squares fit.
- Flick threshold `0.3` touch, `0.6` touchpad. The source computes px/ms; the `end-swipe`
  documentation says px/s. Measure before relying on either.
- Decision: at or above the flick threshold the velocity's direction picks the next snap point;
  below it, the nearest snap point wins (the midpoint).
- Beyond its range: `(1 − 1/(1 + a·d)) / d` with `d = 0.1 × distance`, which never exceeds 10 px.
  This is libadwaita's only rubber band.
- `MIN_ANIMATION_DURATION` and `MAX_ANIMATION_DURATION` (100, 400) are defined and unused.
- Touch drags are handled in the bubble phase, so a descendant's gesture that claims at the same
  threshold wins. Mouse drag is off by default (`allow-mouse-drag`, `:1243`). Touchpad base
  distance 400 px (h), 300 px (v).
- A wheel gesture ends after 150 ms without a step (`SCROLL_TIMEOUT_DURATION`, `adw-carousel.c:22`,
  used at `:572`). `EbbOverscroll` reads it as `scroll_pause_ms` (P63). GTK's wheel step is
  `page_size^(2/3)` (`gtkscrolledwindow.c:1226`), smooth deltas are scaled by 2.5
  (`MAGIC_SCROLL_FACTOR`, `:201`); the helper uses both so a notch pulls what it would have scrolled.
- `AdwNavigationView` reverses its tracker in RTL. `adw_navigation_view_get_previous_page` and
  `AdwNavigationPage:can-pop` are public.

## Reduced motion, animations off

- `adw_get_reduce_motion` is **private**. It reads `GtkSettings:gtk-interface-reduced-motion ==
  GTK_REDUCED_MOTION_REDUCE` (GTK ≥ 4.22); Priel reads the same property.
- What libadwaita changes: the sheet spring loses its overshoot; `AdwNavigationView` crossfades
  **only when the transition is not gesture-driven** — a finger still moves the page.
- `gtk-enable-animations = FALSE` is a separate switch: an `AdwAnimation` jumps to its end value.
  `AdwSpinner` ignores it and keeps spinning, because it conveys progress.
- CSS: `@media (prefers-reduced-motion: reduce)` and `@media (prefers-contrast: more)` both work,
  in a provider that is bound to the settings (see "Pulling, uncovering, progress").

## Colour, opacity, radius

- Roles: accent, destructive, success, warning, error. Each has `--<role>-bg-color` with
  `--<role>-fg-color` (a filled surface and what sits on it) and `--<role>-color` (text or an icon
  on a neutral surface). Never a palette colour, never an `@define-color` name.
- Surfaces: window, view, headerbar, sidebar, card, dialog, popover. `--card-bg-color` is
  **translucent in dark** (`rgb(255 255 255 / 8%)`): nothing can count on a card being opaque.
- `--dim-opacity` 55 % (high contrast 90 %), `--disabled-opacity` 50 % (40 %), `--border-opacity`
  15 % (50 %). `.dimmed` is `opacity: var(--dim-opacity)`; `.dim-label` is its deprecated name.
- Radii: 6; 9 (buttons, menus); 12 (cards, boxed lists); 15 (popovers, dialogs, windows); pill.

## Rows and lists (`_lists.scss`, `_sidebars.scss`)

- `list > row { padding: 2px }`. `AdwActionRow`'s `box.header` has `margin: 0 12px`,
  `border-spacing: 6px`, `min-height: 50px` — so a prefix starts **14 px** from the row's edge.
- `.rich-list > row { padding: 8px 12px; min-height: 32px }`.
- `.navigation-sidebar > row { padding: 0 }` and the padding returns on the child (`3px 14px`,
  min-height 36 px), with the comment *"We have a context menu on these rows … Otherwise the edges
  would be unclickable, and the menu would be positioned wrong"*. This is libadwaita's own pattern
  for a wrapper inside a row.
- A boxed list puts its radii on the **row**: top corners on `:first-child`, bottom corners on
  `:last-child`, 12 px; `.boxed-list-separate` rounds every row. Rows carry a 1 px bottom
  separator (`--card-shade-color`) and a focus ring at offset −1 px.
- States live on `row.activatable`: `:hover`, `:active`, and `.has-open-popup` (drawn like hover)
  for the row whose menu is open. In a boxed list: 3 % and 8 % of `currentColor`.
- Icons are 16 px (`-gtk-icon-size`), large icons 32 px. Header bar min-height 47 px. Spacing
  steps are 3, 6, 12, 18, 24, 36.
- A widget with `overflow: hidden` clips its children to its **rounded** padding box and draws its
  outline after the clip (`gtkwidget.c:12217`). With `border-radius: inherit` a row's child
  therefore takes the row's corners without a rule on the row, and the focus ring stays whole.
- A symbolic icon with a direction is looked up with the `-rtl` suffix first in RTL
  (`gtkicontheme.c:2196`). The widget does not mirror anything itself.

## Context menus

- libadwaita's own (`adw-tab-box.c`, `adw-sidebar.c`): `gtk_popover_menu_new_from_model`, position
  bottom, **no arrow**, `halign: start`, pointing at a 0×0 rectangle at the press point; from the
  keyboard at the item's bottom start corner. A `setup-menu` signal runs first. Long press is
  touch-only with delay factor 2, because those items can also be dragged.
- **`GtkPopoverBin`** (GTK ≥ 4.22, `gtkpopoverbin.h`): `child`, `menu-model`, `popover`,
  `handle-input`. It opens on a secondary click, a touch-only long press (factor 1,
  `gtk-long-press-time` 500 ms), and the menu shortcut (`gtk_shortcut_trigger_create_for_menu`:
  Menu key, Shift+F10); it installs `menu.popup` and puts `.has-open-popup` on its **child**. The
  popover it builds from a model keeps its arrow and is not start-aligned; a keyboard popup points
  at the whole bin. An app can hand it a configured popover instead.
- A long press gives up once the finger has moved past the drag threshold
  (`gtkgesturelongpress.c:167`, 8 px by default), so it never competes with a swipe that claims at
  16 px.
- `gtk_popover_set_pointing_to` stores a rectangle of at least 1 × 1 (`gtkpopover.c:2263`), so a
  menu "at the press point" starts 1 px below it. *Measured:* press at 481,178, menu at 481,179.
- A popover opens and closes without a transition: `_popovers.scss` has none and `gtkpopover.c`
  animates nothing. While it is open it holds a grab (`gtkpopover.c:1247`), so no key reaches the
  widgets below it. `AdwNavigationView` binds Back, Forward, Alt+Left, Alt+Right and Escape on
  itself (`adw-navigation-view.c:2120` to `:2128`), and with a menu open none of them arrives
  (*measured*).
- Row state colours, as a share of `currentColor`: hover and `.has-open-popup` 4 %, active 8 % in
  a list (`$view_hover_color`, `$view_active_color`, `_colors.scss:274`); 7 % and 16 % in a
  `.navigation-sidebar` and on `.osd` (`_colors.scss:268`). They change on `$row_transition`,
  `background-color 200ms $ease-out-quad` (`_lists.scss:1`). High contrast adds an inset 1 px ring
  to a sidebar row with `.has-open-popup` (`_sidebars.scss:179`). A plain list row gets none
  (*measured*: no pixel differs outside the popover).
- `GTK_ACCESSIBLE_PROPERTY_HAS_POPUP` becomes `ATSPI_STATE_HAS_POPUP`
  (`gtk/a11y/gtkatspicontext.c:314`). Orca 51.1 says "opens popup" after the name at verbose
  speech and nothing at brief (`speech_generator.py:1730`). libadwaita sets the property on a
  sidebar row that has a menu (`adw-sidebar.c:1085`).
- A widget action without a parameter is exported as an accessible action while it is enabled
  (`gtk/a11y/gtkatspiaction.c:844`). A disabled widget action still ends the lookup, and an action
  of the same name further up is not tried (`gtkactionmuxer.c:848`).
- A menu item's label takes its mnemonic from an underscore (`gtkmodelbutton.c:716`).

## Progress, type, accessibility

- `AdwSpinner`: natural size 16 px, 16 to 64 px by allocation, sized with `width-request` and
  `height-request`. No determinate mode and no way to pause it.
- Type: `.title-1` to `.title-4`, `.heading`, `.body`, `.caption-heading`, `.caption`, `.numeric`,
  `.dimmed`. A subtitle is `font-size: smaller` plus `.dimmed`. No font size of its own, ever.
- GTK 4.24 has no API for custom accessible actions, but it exports a widget's own `GAction`s as
  accessible actions (`add_muxer_actions`, `gtk/a11y/gtkatspiaction.c:844`, and through AccessKit
  since 4.24, MR !10245). Only enabled actions without a parameter count (`is_valid_action`,
  `:824`), and only while the widget is sensitive. Name and localized name are the action's name,
  the description is empty. So an action installed with `gtk_widget_class_install_action` reaches
  Orca without a workaround, but without a label.
- No public call tells a widget whether a named action is enabled: `gtk_widget_class_query_action`
  (`gtkwidget.h:968`) lists a class's own actions only, and the action muxer is private.
- A container that adds no meaning has `GTK_ACCESSIBLE_ROLE_GROUP` (`adw-banner.c:498`,
  `adw-button-content.c:278`). A `GtkImage` is `GTK_ACCESSIBLE_ROLE_IMG` by default
  (`gtkimage.c:284`) and is set to presentation when it only repeats its surroundings.
- `gtk_accessible_announce` exists, but
  `GtkTestATContext` does not record announcements, so a test observes them through an internal
  seam, not through GTK.

## Shell, window and pages

- `AdwApplicationWindow` requests 360×200 (`adw-application-window.c:296`). The HIG's phone
  minimum is 360×294 and its smallest desktop 1024×600 (`guidelines/adaptive.rst`).
- Split views: `min-sidebar-width` 180, `max-sidebar-width` 280, `sidebar-width-fraction` 0.25,
  `sidebar-width-unit` `sp` (`adw-overlay-split-view.c`). Collapsed, the overlay is
  `CLAMP (width, min, max)`. libadwaita's demo sets the minimum to 220 and collapses at
  `max-width: 500sp`; Files collapses at 682sp and switches the unit to `px` there.
- `ADW_SWIPE_BORDER` 32 px: the edge strip of `AdwOverlaySplitView`'s show gesture, touch only.
  With `enable-show-gesture` FALSE and the sidebar closed the split view reports one snap point
  and the tracker denies the sequence.
- `AdwOverlaySplitView`'s gesture, *measured* for P59 at 360 × 740 (`sidebar-gesture.md`):
  `enable-show-gesture` and `enable-hide-gesture`, both TRUE, since 1.4
  (`adw-overlay-split-view.h:66-76`). Touch only in both directions: the swipe area for anything
  but a drag is empty (`adw-overlay-split-view.c:1270-1277`) and a mouse drag does nothing. The
  distance is the sidebar's width (280 px), the snap points 0 and 1, so the commit is half the
  width or a flick. Settle: spring (1, 0.5, 500) with the release velocity over the distance,
  clamped only towards closed (`:273-292`), about 220 ms to open from 0.53; unchanged under
  reduced motion, a jump with animations off. The hide area is the sidebar's visible part; a
  touch on the dimmed content closes at its release through a capture-phase click
  (`:1141-1146`). A docked sidebar can be swiped away too. The open fraction has no public
  setter; `adw_swipeable_get_progress` reads it.
- The split view's dimming is `overlay-split-view > dimming`, `background: var(--shade-color)`
  at an opacity equal to the open fraction (`_drawing.scss:125-128`, `adw-shadow-helper.c:249`),
  with a 56 px `> shadow` and, under high contrast, a 1 px `> border`. `--shade-color` is
  `RGB(0 0 6 / 7%)`, dark `/ 25%` (`_colors.scss:79`, `:141`). The collapsed sidebar's class is
  `background` up to 1.9 and `overlay-pane` from 1.10, both the window colours
  (`_sidebars.scss:90-93`).
- `AdwViewSwitcherSidebar` (1.9) drives an `AdwViewStack`; sections come from
  `AdwViewStackPage:starts-section` and `:section-title`, and `::activated` is the hook for
  closing a collapsed sidebar.
- A header bar inside a toolbar view is 46 px (`_header-bar.scss:96`); `.toolbar` has
  `padding: 6px; border-spacing: 6px`, and libadwaita's demo gives a bottom bar 46 px.
- `.rich-list > row > box { border-spacing: 12px }` (`_lists.scss:109`).
- Page margins: `preferencespage` content `margin: 24px 12px; border-spacing: 24px`
  (`_preferences.scss:1`). `AdwClamp`: maximum 600, tightening threshold 400.
- `AdwStatusPage`: icon 128 px at `--dim-opacity`, title `.title-1`, spacing 12 px;
  `.compact` 96 px and `.title-2` (`_misc.scss:126`).
- An `AdwToast` title is Pango markup by default (`use-markup` TRUE): escape user text.

## Pulling, uncovering, progress (read for P20, same sources)

- Beyond a range the tracker multiplies the swipeable's distance by
  `OVERSHOOT_DISTANCE_MULTIPLIER` 0.1 (`adw-swipe-tracker.c:31`, `:275`). In pixels the distance
  cancels out: `e` px past the range show as `10 × e / (10 + e)` px, whatever the range is.
- At a bound without overshoot the tracker pins the value and moves its reference with it
  (`progress = self->progress = lower`, `:427`): the sequence stays claimed, nothing is handed
  back, and the first movement the other way tracks at once. At the claim it sets
  `prev_offset = offset` (`:743`), so the threshold travel is swallowed and nothing jumps.
- A cancelled drag ends the swipe like a release that cancels (`gesture_cancel`, `:530`).
- `GtkSettings:gtk-dnd-drag-threshold` defaults to 8 px (`gtksettings.c:428`).
  `GtkScrolledWindow` claims a touch when one axis has moved **more than** that
  (`gtkscrolledwindow.c:992`, `gtk_drag_check_threshold_double`, `gtkdragsource.c:845`).
- `AdwBottomSheet` pauses its running animation when a swipe begins (`adw-bottom-sheet.c:1067`)
  and rounds every position to whole pixels (`:630`).
- An `AdwAnimation` jumps to its end when its widget is not mapped (`adw-animation.c:229`).
- `GtkStack`: transition duration 200 ms (`gtkstack.c:2953`). Under reduced motion a homogeneous
  stack turns every transition into a crossfade (`:1333`); with animations off, or unmapped, it
  switches without one (`:1397`). The page that is not visible is hidden from assistive
  technology (`:1501`).
- `GtkRevealer` does not animate under reduced motion (`gtkrevealer.c:296`). `AdwBanner` is a
  revealer (`adw-banner.ui:9`): a strip that opens above the content at any scroll position, and
  the precedent for one that opens without a finger.
- CSS transitions do not run with animations off (`gtkcsswidgetnode.c:127`). libadwaita's
  stylesheet has no `prefers-reduced-motion` rule at all, so a 200 ms opacity change is not motion
  in its sense.
- `gtk_widget_set_opacity` multiplies with the CSS `opacity` (`gtkwidget.c:12157`) and is stored
  in steps of 1/255 (`:10913`).
- `AdwSpinner` has the role `progress-bar` and is always busy (`adw-spinner.c:124`, `:140`). An
  `AdwSpinnerPaintable` without a widget draws one still frame (`adw-spinner-paintable.c:376`),
  which is what a reference can compare against.
- `view-refresh-symbolic` is in the Adwaita icon theme (`symbolic/actions/`), with no RTL variant.
- A flat top bar of an `AdwToolbarView` draws its shadow on the scrolled window below, and only
  while that is scrolled (`_toolbars.scss:342`).
- Containers that add no meaning use the role `group` (`adw-clamp.c:244`,
  `adw-toolbar-view.c:723`, `adw-navigation-view.c:2132`).
- `gtk_accessible_announce`: low and medium priority are polite, high is assertive
  (`gtkatspicontext.c:1669`). `AdwToastOverlay` announces at medium (`adw-toast-overlay.c:306`).
- libadwaita adds its stylesheet at `GTK_STYLE_PROVIDER_PRIORITY_THEME`
  (`adw-style-manager.c:462`).
- A `GtkCssProvider`'s media features start at "no preference" (`gtkcssprovider.c:656`). GTK binds
  only its own providers to the settings (`gtksettings.c:1123`) and libadwaita sets its own
  (`adw-style-manager.c:279`). A provider of an app or a library has to bind
  `gtk-interface-contrast` to `prefers-contrast` itself (and the two others likewise), or its
  `@media` rules never match. *Measured* 2026-11-25 under `hc`: unbound, the rule is ignored;
  bound, it applies.
- `.osd` on anything but a button or a progress bar: colour `RGB(255 255 255 / 90%)` on
  `RGB(0 0 0 / 70%)`, `border: none`, `background-clip: padding-box` (`_common.scss:43`,
  `_colors.scss:291`). No shadow, no radius, no high-contrast rule. It is the surface libadwaita
  puts under controls that lie over content.
- `button.osd` is 32 px at least on `RGB(0 0 0 / 65%)`, and under `prefers-contrast: more` it gets
  `box-shadow: 0 0 0 1px currentColor` (`_buttons.scss:112`, `:121`). That ring is the only
  high-contrast treatment an OSD surface has.
- `.circular` styles buttons only (`_buttons.scss:313`). A round OSD surface that is not a button
  exists once: `GtkVideo`'s overlay icon, a `GtkImage` with `osd` (`gtkvideo.ui:14`), rounded by a
  rule of its own (`video image.osd`, `_misc.scss:75`). A widget that wants one writes its own
  radius rule, with the pill radius.
- `GtkRevealer`, beyond the above: 250 ms by default (`gtkrevealer.c:770`), eased out cubic
  (`:261`). A crossfade draws the child at the position as its opacity (`:654`). A change of
  direction starts from the current position (`:305`). At position 0 the child is not
  child-visible (`:226`). It animates only when mapped, with animations on and motion not reduced
  (`:293`). `child-revealed` notifies when a transition has ended (`:247`). Its role is `group`
  (`:755`). `GtkVideo` brings its controls in over the picture with a crossfade revealer
  (`gtkvideo.ui:38`).
- A widget with `can-target` FALSE is not picked, so events reach what lies under it
  (`gtkwidget.c:10508`).

## Scrolling (read for P32)

Sources here: GTK 4.24.1 (`gtk/gtkscrolledwindow.c` unless another file is named), libadwaita
`42f647ff`, and AOSP tag `android-14.0.0_r1`. The first list is what stock does. The second list
holds values that are **not Adwaita**: the scroll view borrows them from Android and iOS because
decision 0007 and the P32 brief name them. They are allowed in `PrielScrollView` only.

Stock:

- Kinetic scrolling decelerates as `v·e^(−4t)` (`DECELERATION_FRICTION` 4, `:182`), so a release
  at `v` px/s travels `v / 4` px. The curve is private (`gtkkineticscrolling.c`) and has no
  setter.
- The release velocity is the mean over the last 150 ms (`gtkgestureswipe.c:45`, `:192-193`).
- A fling during a fling accumulates: same direction and `|v| ≥ 0.33 |last|` adds
  `last × min ((v − 0.33 last) / (0.67 last), 6)` (`:184-186`, `:3414-3433`).
- A touch drag claims at `gtk-dnd-drag-threshold` and then sets the value to the start minus the
  whole offset, so the content jumps by the threshold (`:992-1010`). There is no axis lock.
- `kinetic-scrolling` FALSE takes the drag, swipe, long-press and pan gestures out
  (`GTK_PHASE_NONE`, `:2664-2686`). The scroll controllers for wheel and touchpad stay (`:2216`,
  `:2226`), with their own kinetic path and the glow.
- An axis may scroll when its scrollbar is visible or its policy is `external` (`:917-930`). A
  drag that begins on a scrollbar, or where no axis may scroll, is denied (`:939-957`). A long
  press denies the drag (`:1057`).
- Past the end stock moves nothing. It draws the `overshoot` node as a glow, up to
  `MAX_OVERSHOOT_DISTANCE` 100 px (`:181`, `:2010`), from an unclamped value that is private
  (`:3300`).
- libadwaita styles the glow and four undershoot classes on the scrolled window:
  `undershoot-top`, `undershoot-bottom`, `undershoot-start`, `undershoot-end`
  (`_scrolling.scss:132-166`).
- `edge-reached` fires from the adjustment's value change, whoever wrote it (`:3623-3656`).
  `edge-overshot` fires with the stock overshoot only (`:3346`).
- Kinetic deceleration is not gated by `gtk-enable-animations`. Only animated scrolling by
  keyboard is (`:3684`).
- A non-scrollable child is wrapped in a `GtkViewport` (`:4360-4367`). The scrolled window's role
  is `generic` (`:913`). Its scrollbars have the role `scrollbar` and are a `GtkAccessibleRange`
  that writes the adjustment (`gtkscrollbar.c:114-143`, `:259`). The scrolled window sets the
  `controls` relation from them to the child (`:4383-4387`). GTK answers AT-SPI `ScrollTo` and
  `ScrollToPoint` with "not supported" (`a11y/gtkatspicomponent.c:214`, `:218`).
- A touch sets `:active` on the touched widget and all its ancestors at touch-down
  (`gtkmain.c:1404-1407`, `gtkwindow.c:6860-6885`) and clears it at touch-up (`gtkmain.c:1351-1355`).
  There is no delay and no setting for one. The public `gtk_widget_set_state_flags` and
  `gtk_widget_unset_state_flags` change the flag. GTK's own counter is private
  (`gtkwidget.c:13544-13567`).
- A claimed sequence is cancelled or denied on every other gesture in the pick stack
  (`gtkwidget.c:2360`, `:2405-2432`).
- `gtk_widget_allocate` with a transform and an unchanged size does not lay the subtree out again
  (`gtkwidget.c:4352`).
- A private scrollable that forwards the adjustments exists once in libadwaita
  (`adw-clamp-scrollable.c:72`, `:441-453`).

Borrowed, not Adwaita:

- Fling curve: Android's spline. `DECELERATION_RATE = log 0.78 / log 0.9`, `INFLEXION` 0.35,
  `START_TENSION` 0.5, `END_TENSION` 1.0, 100 samples (`OverScroller.java:584-591`, table
  `:599-629`). Physical coefficient `9.80665 × 39.37 × ppi × 0.84` (`:639`), `ppi` = 160 × density.
  Deceleration, distance and duration `:778-789`. Position and velocity `:916-931`.
- Friction 0.015 (`ViewConfiguration.java:262`). Minimum fling 50 dp/s (`:230`), maximum 8000 dp/s
  (`:235`). Touch slop 8 dp (`:181`), the same number as GTK's default threshold.
- One logical pixel stands for one dp. No density figure is read from the display.
- Velocity: least squares of degree 2 (`VelocityTracker.cpp:65-66`) over 100 ms
  (`VelocityTracker.h:208`). A finger that rests 40 ms has stopped (`VelocityTracker.cpp:79`).
- Press feedback: `TAP_TIMEOUT` 100 ms before a press shows inside a scrolling container
  (`ViewConfiguration.java:122`), `PRESSED_STATE_DURATION` 64 ms for a tap that was quicker
  (`:72`).
- Rubber band: iOS, `f (x) = (1 − 1 / (x·c / d + 1)) × d` with `c` = 0.55 and `d` the view
  dimension ([`vibeos-smoothness.md`](../research/vibeos-smoothness.md), "iOS formula"). It is
  `ebb_rubber_band (c × x, 1 / d)`.
- Fling accumulation: Android's flywheel. *Not used since P78: a flick on a running fling is its own velocity.* A new fling in the direction of one that has not
  finished adds the old velocity as it is (`OverScroller.java:425-431`, on by default `:63-64`).
  A list keeps a caught fling alive while the finger moves at the minimum fling velocity or faster
  in its direction, checked 40 ms after the touch-down and every 40 ms after it
  (`AbsListView.java:4083`, `:4899-4924`, `:5034-5035`). AOSP does not cap the sum. The scroll
  view caps it at the maximum fling velocity. It does not use GTK's rule above.

Adwaita values the scroll view uses: the navigation spring (1, 1, 1000) for the spring back
(clamp TRUE) and for the bounce (clamp FALSE), the bottom sheet's epsilon 0.0001 for the bounce,
and whole-pixel rounding. A critically damped spring from 0 to 0 with initial velocity `v` moves
`v·t·e^(−ωt)`, `ω = √1000` (`adw-spring-animation.c:128-133`): its peak is `v / (e·ω)` at `1 / ω`
= 31.6 ms, and it never crosses 0. Clamped, a spring whose start is its target ends at once
(`:195-199`).

## Paging and view switchers (read for P51)

Sources here: libadwaita `42f647ff` (`src/`), GTK's source (`gtk/`), the HIG's source
(`patterns/nav/`), and Priel's own preset. *Measured* means the installed libadwaita 1.10.0 and
GTK 4.24.1 under `dev/headless-run` at 360 px wide on 2026-11-27.

The stack:

- `AdwViewStack` is final (`adw-view-stack.h:90`), CSS name `stack`, role `group`
  (`adw-view-stack.c:1642-1643`). Its pages are `AdwViewStackPage` objects (`.h:28`) with `child`,
  `name`, `title`, `use-underline`, `icon-name`, `needs-attention`, `badge-number`, `visible`,
  `starts-section` and `section-title` (`.c:354-466`). A page has the role `tab-panel` (`:490`)
  and takes its accessible label from the title without the mnemonic (`:1714-1724`). Pages are
  appended (`adw_view_stack_add*`, `.h:96-108`) and removed (`:115`). There is no insert and no
  reorder. `adw_view_stack_get_pages` (`.h:166`) is the selection model every switcher reads.
- Its documentation says that it "doesn't provide a way to transition" between pages (`:30`). It
  has a crossfade and nothing else (`:47-49`): `enable-transitions`, default FALSE (`:1588-1589`),
  200 ms `ADW_EASE` (`:1653`). Neither it nor `GtkStack` (`gtkstack.h:161-171`) has a public
  transition position.
- `adw_view_stack_set_visible_child` (`:945`) skips a running crossfade (`:1007-1008`), makes the
  new child child-visible and moves the focus into it if the old page held it (`:1022-1031`). A
  page counts as visible when its `visible` and its widget's are both TRUE (`:1067`). Hiding the
  visible page selects the first visible one (`:1062-1082`).
- The stack allocates its visible child at 0,0 at full size (`:1255-1287`) and draws only that
  child outside a crossfade (`:1228-1251`).
- *Measured:* a parent can show a second page of a stock stack with public API only and without
  a warning. `gtk_widget_set_child_visible (page, TRUE)` (`gtkwidget.h:469`),
  `gtk_widget_size_allocate` beside the visible child, and `gtk_widget_snapshot_child (stack,
  page, snapshot)` (`gtkwidget.h:914`) under a translation. The page maps, picking hits the right
  page, and `adw_view_stack_set_visible_child` or `gtk_widget_set_child_visible (page, FALSE)`
  afterwards leave the stack consistent.
- *Measured:* with `enable-transitions` TRUE a change of the visible child crossfades for about
  11 frames. Setting it FALSE before the call and TRUE again once `transition-running`
  (`.h:163`) has notified FALSE shows the new page in the same frame. Setting it TRUE again right
  after the call still crossfades.

The switchers:

- `AdwViewSwitcher` is final (`adw-view-switcher.h:25`). Its whole API is `new` (`:33`), `policy`
  (`:36`, `:38`) and `stack` (`:42`, `:44`). It has no fraction, no indicator and no accessor for
  its buttons. CSS name `viewswitcher` with `.narrow` or `.wide` (`adw-view-switcher.c:465`,
  `:82`), a homogeneous box layout (`:466`, `:475`), role `tab-list` (`:467`), policy `narrow` by
  default (`:450`).
- It creates one button per page in the model's order (`populate_switcher`, `:231`) and builds
  them all again when the model changes (`:259-264`). A button is a private flat
  `GtkToggleButton` with the role `tab` (`adw-view-switcher-button.c:337`,
  `adw-view-switcher-button.ui:6`), visible when its page is visible and has a title or an icon
  (`adw-view-switcher.c:178`). A click selects the page in the model (`:126-146`), and the
  model's selection sets the button's `:checked` and its accessible `selected` state
  (`:215-217`, `:283-289`). A title with `use-underline` gives the button its mnemonic
  (`adw-view-switcher-button.c:67-74`).
- The selection is drawn by the button's `:checked` state alone. Nothing in the switcher slides,
  in C or in CSS.
- `AdwViewSwitcherBar` is final (`adw-view-switcher-bar.h:25`): `new` (`:28`), `stack` (`:31`,
  `:33`), `reveal` (`:37`, `:39`). CSS name `viewswitcherbar` (`adw-view-switcher-bar.c:263`). It
  is a `GtkActionBar` around a centred narrow switcher with 10 px side margins
  (`adw-view-switcher-bar.ui`), revealed only while `reveal` is set and more than one page is
  visible (`.c:104-126`). It has no gesture.
- `AdwInlineViewSwitcher` (final, `adw-inline-view-switcher.h:32`) is an `AdwToggleGroup`, whose
  selection changes by a CSS colour transition and by nothing in C. `AdwViewSwitcherTitle` is
  deprecated since 1.4.
- Stylesheet (`_view-switcher.scss`): `viewswitcher` has `border-spacing: 3px` and
  `min-height: 34px` (`:1-3`), `.narrow` margins of −3 px above and below (`:5-9`), buttons
  without padding (`:11-12`). The file has no `:checked` rule, so the selection is the flat
  button's.
- A flat button (`_buttons.scss:235`) is transparent. Hover is 7 % of `currentColor`, active
  16 %, `:checked` 10 % (`$selected_color`), checked and hovered 13 %, checked and active 19 %
  (`_colors.scss:268-272`, `_buttons.scss:250-262`). Under `prefers-contrast: more` hover, active
  and `:checked` add `box-shadow: inset 0 0 0 1px $border_color` (`_buttons.scss:241-247`), which
  is `color-mix(in srgb, currentColor var(--border-opacity), transparent)` (`_colors.scss:263`).
  The radius is `$button_radius`, 9 px (`_common.scss:8`). Background and shadow change on
  `$button_transition`, 200 ms `$ease-out-quad` (`:6-7`).
- An action bar paints `--headerbar-bg-color` (`_toolbars.scss:191-195`). As a top or bottom bar
  of an `AdwToolbarView` it is transparent (`%actionbar-inline`, `:218-232`, `:267-274`), by a
  descendant selector, so a widget between the toolbar view and the bar does not undo it.
- *Measured* at 360: an `AdwViewSwitcherBar` is 360 × 46 with three buttons of 100 × 40 at x 27,
  130 and 233 (pitch 103), 3 px above and below. With two visible pages the buttons are at x 79
  and 182. A wide `AdwViewSwitcher` as a header bar's title is 348 × 34 at 6,6 with buttons of
  114 × 34 at x 0, 117 and 234 (pitch 117). At 200 % text the bar is 360 × 55 with buttons of
  104 × 49 at x 21, 128 and 235 (pitch 107), and the header's buttons are 114 × 40 at the same x.
  The narrow button's minimum natural width is 100 (`adw-view-switcher-button.c:29`).
- *Measured:* a widget that holds a stock switcher or bar as its only child changes no pixel.
  What it draws before the child shows through the buttons that are not checked, and through an
  inline action bar.
- *Measured:* a CSS class that sets `background: transparent; box-shadow: none` on the checked
  button and `transition: none` on all of them, plus a 10 % `currentColor` rectangle with a 9 px
  radius at the checked button's bounds, gives the stock picture exactly, in light, dark, high
  contrast and RTL. Taking that class off lets the stock background fade in over 200 ms, about
  12 frames. Swapping it in a tick callback for a class that keeps only `transition: none`, and
  removing that one at the frame clock's `after-paint` (`gdk/gdkframeclock.c:244`), shows the
  stock background in the same frame. The swap from an idle is one frame late.
- The HIG wants three to five views in a switcher (`view-switchers.rst:14`) and the switcher at
  the bottom edge when the window is too narrow for the header bar, "with the `ViewSwitcher` and
  `ViewSwitcherBar` widgets" (`:18`).

The carousel, the only stock widget that pages under a finger:

- `AdwCarousel` is final (`adw-carousel.h:24`) and holds widgets, not page objects
  (`adw_carousel_prepend`, `_append`, `_insert`, `:30`, `:33`, `:36`). It never calls
  `gtk_widget_set_child_visible`, so every page stays mapped. It skips children that are not
  visible (`adw-carousel.c:706`, `:813`).
- `spacing` defaults to 0 (`:1062`): pages touch edge to edge. It draws no shadow and dims
  nothing. `AdwNavigationView` does (`adw-navigation-view.c:1730`), because its pages overlap.
- Spring (1, 0.5, 500), clamped (`:1224-1226`), settable (`scroll-params`, `.h:75`). A swipe
  that begins pauses the running animation (`:412-416`). `position` is public and read-only
  (`.h:60`, `:1037`), in pages, and `AdwCarouselIndicatorDots` and `AdwCarouselIndicatorLines`
  redraw on `notify::position` (`adw-carousel-indicator-lines.c:410`): the stock precedent for an
  indicator that follows a drag.
- `interactive` (`:1052`) is the tracker's `enabled` and nothing else (`:1702-1705`).
  `allow-mouse-drag` defaults to TRUE (`:1089-1093`), `allow-scroll-wheel` to TRUE (`:1201`),
  `allow-long-swipes` to FALSE (`:1113-1117`). `page-changed` fires when a settle has ended
  (`:375`).
- A tracker without long swipes moves at most one snap point to either side of where the swipe
  began (`get_bounds`, `adw-swipe-tracker.c:250-269`).
- `lower-overshoot` and `upper-overshoot` default to FALSE (`adw-swipe-tracker.c:1268-1269`,
  `:1280-1281`), and a touch that would start past the first or last snap point is denied
  (`:725-738`). Only the bottom sheet (`adw-bottom-sheet.c:459`, `:1252`), the navigation view
  (`adw-navigation-view.c:1420`) and the overlay split view (`adw-overlay-split-view.c:1121`)
  turn overshoot on. The carousel never does: a stock carousel has no rubber band at its ends.

Keys:

- `AdwViewStack`, `AdwViewSwitcher`, `AdwViewSwitcherBar`, the switcher's button and
  `AdwInlineViewSwitcher` install no key binding and no shortcut. The keyboard reaches a page
  through the switcher's buttons: Tab, the arrow keys' focus movement (`gtkwindow.c:1349-1352`),
  Space or Enter, and the mnemonic.
- `AdwCarousel` binds the plain arrow keys, Page Up, Page Down, Home and End (`:1167-1188`).
- The stock keys for "the page before, the page after" are Ctrl+Page Up and Ctrl+Page Down:
  `GtkNotebook` (`gtknotebook.c:1452-1456`, Page Up is −1) and `AdwTabView`
  (`adw-tab-view.c:2207-2214`, in the capture phase with global scope, `:2866-2869`), and the
  HIG's tab pattern lists them (`tabs.rst:36`). `GtkScrolledWindow` binds the same two keys to
  scrolling sideways by a page (`gtkscrolledwindow.c:899-900`) and lets them pass when it cannot
  scroll sideways (`:2995-2998`). `GtkTextView` uses them itself (`gtktextview.c:1737-1740`).
- `GtkNotebook` names a tab without a label `_("Page %u")` (`gtknotebook.c:4370`).
- A key bound with `gtk_widget_class_add_binding_action` (`gtkwidget.h:350`) sits in a shortcut
  controller on the widget itself (`gtkwidget.c:2529-2531`), in the bubble phase
  (`gtkeventcontroller.c:250`) and with local scope (`gtkenums.h:1097-1098`). It answers a key
  that reaches the widget from the focus inside it, after every descendant has let the key pass.
  `AdwTabView` asks for more, the capture phase and global scope, because a tab's keys must work
  from anywhere in the window. A widget action is installed with
  `gtk_widget_class_install_action` (`gtkwidget.h:957`) and turned off and on with
  `gtk_widget_action_set_enabled` (`:976`).

Priel's preset (`src/priel-adwaita-preset.c:33-44`), which holds the tracker's values above in
the units Ebb works in:

- Arm distance max(72 px, 35 % of the extent), `ebb_is_armed` (`behaviour/ebb-decision.c:11`):
  126 px at 360. It is the commit distance of every Priel swipe that has two outcomes.
- Flick 300 px/s for a touch and 600 scroll units per second for a touchpad: the tracker's 0.3
  and 0.6, read as px/ms. `ebb_decide` (`:21`) commits on a flick in the offset's direction,
  cancels on one against it, and otherwise commits when armed.
- `flick_reverses` TRUE, read by `ebb_settle_direction` (`:72-85`) only: the paging variant of
  the decision. It answers −1, 0 or 1, the page before, the same page or the page after. A flick
  against the offset is projected as `AdwSwipeTracker` projects it (`:33-69`,
  `adw-swipe-tracker.c:441-470`) and may turn the page the other way. *Measured* at extent 360,
  touch, as (offset px, velocity px/s) → answer: (126, 0) → 1, (125, 0) → 0, (20, 300) → 1,
  (20, 299) → 0, (1, 300) → 1, (359, 0) → 1, (20, −299) → 0, (20, −300) → −1, (125, −300) → 0,
  (200, −300) → 1, (200, −1000) → 0, (200, −2000) → −1, (0, 300) → 0, and the mirror for a
  negative offset. Touchpad: (20, 600) → 1, (20, 599) → 0, (20, −600) → −1.
- *Measured* for P51, the navigation spring over progress, clamped, width 360
  (`adw_spring_animation_get_estimated_duration`): back to rest from 20 px 189 ms, from 126 px
  255 ms, from 180 px 268 ms, from 359 px 292 ms. On to the next page from 20 px at 300 px/s
  290 ms, from 48 px at 300 px/s 286 ms, from 126 px at rest 277 ms, from 126 px at 1000 px/s
  273 ms, from 180 px at rest 268 ms, from 20 px at 2000 px/s 284 ms, from 340 px at rest 189 ms.

What the pager's mechanism rests on, read and *measured* on 2026-11-28:

- `set_visible_child` (`adw-view-stack.c:945-1058`) returns early for the page that is already
  visible, records the old page as `last_visible_child` (`:1012`), notifies `visible-child`,
  `visible-child-name` and the model's selection, sets `transition-running` TRUE and plays the
  animation. `transition_done_cb` (`:933-943`) then sets the old page child-visible FALSE
  (`:935`) and notifies `transition-running` FALSE. `adw_view_stack_set_enable_transitions`
  (`:2547-2563`) sets that animation's duration to 0 when FALSE (`:2563`), so the callback still
  runs, one frame later.
- `stack_remove` (`:1184-1225`, public `adw_view_stack_remove`, `:2261-2283`) sets the visible
  child to NULL when the visible page is removed, and selects no other.
- *Measured:* turning the stack in the middle of a slide and showing the old page beside the new
  one fails unless the parent shows the old page again from `notify::transition-running`. With
  `enable-transitions` FALSE the old page is unmapped one frame after the call. With the app's
  TRUE restored right after the call the new page crossfades and the old one is hidden when the
  fade ends. Turning the stack only once the slide has ended needs neither repair.
- `gtk_widget_allocate` (`gtkwidget.h:301`) takes a transform, so a parent can move a child
  without the child's layout knowing. `gtk_widget_set_child_visible (widget, FALSE)` takes the
  focus and the default away from the widget and its descendants (`gtkwidget.c:7070`) and unmaps
  it (`:7080`).
- The public calls the pager and the bin use, by header line. `adw-view-stack.h`:
  `adw_view_stack_page_get_visible` (`:70`), `adw_view_stack_get_visible_child` (`:127`),
  `adw_view_stack_set_visible_child` (`:129`), `adw_view_stack_get_enable_transitions` (`:151`)
  and `adw_view_stack_set_enable_transitions` (`:153`). `adw_view_switcher_get_stack`
  (`adw-view-switcher.h:42`). `adw_carousel_append` takes a widget (`adw-carousel.h:33`).
  `gtkwidget.h`: `gtk_widget_compute_bounds` (`:489`) and `gtk_widget_set_overflow` (`:531`). A
  new stack is homogeneous on both axes (`adw-view-stack.c:1651-1652`), so a page that is not
  visible still counts in its request.
- An `AdwAnimation` emits `done` from its tick callback (`adw-animation.c:180-198`, `:717`), so
  in the update phase of a frame, before that frame is painted. With animations off or its widget
  unmapped it emits `done` inside `adw_animation_play` (`:229-231`). An unmap while it plays skips
  it to its end (`:243-245`), so `done` follows there too.
- `AdwNavigationView` installs its page changes as widget actions, `navigation.push` and
  `navigation.pop` (`adw-navigation-view.c:2115`, `:2117`). Under reduced motion it crossfades
  only a transition that no gesture drives (`:898-899`): a finger still slides the page.
- `ebb_settle_direction`, further vectors at extent 360, touch: (126, −300) → 0,
  (300, −1500) → 0. Touchpad: (200, −600) → 1. An answer of −1 from a positive offset lands on
  the page on the other side of where the swipe began, as `AdwSwipeTracker`'s projection does
  (`adw-swipe-tracker.c:441-470`).
- *Measured,* the navigation spring as above, from a positive offset to −1, the page on the
  other side: from 20 px at −300 px/s 294 ms, from 20 px at −2000 px/s 289 ms, from 200 px at
  −2000 px/s 304 ms.
- An announcement of Priel's is made at `GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM`, the polite
  priority `AdwToastOverlay` uses, see "Pulling, uncovering, progress".

## Selection (read for P53)

Read on 2026-11-28 for `selection-mode.md`. Stylesheet and libadwaita lines are `42f647ff`, GTK
lines are `d706775788` (4.23.2-118), HIG lines are `97028ea`. *Measured* means a prototype of
stock widgets under `dev/headless-run` with libadwaita 1.10.0 and GTK 4.24.1.

- `widgets/_checks.scss:83-95`: `checkbutton.selection-mode` rounds the button and its `check` to
  100 px and gives the `check` 7 px of padding. The base `check` (`:20-27`) is 14 × 14 px with
  3 px of padding, changes on `$button_transition`, and draws its empty state as
  `box-shadow: inset 0 0 0 2px $trough_color`, under `prefers-contrast: more` in `$border_color`
  (`:29-31`). `:checked` fills with `--accent-bg-color` and draws the mark in `--accent-fg-color`
  (`:52-56`). `checkbutton` itself has 3 px of padding (`:3-6`). *Measured:* a
  `.selection-mode` check button with no label is 34 × 34 px. `doc/style-classes.md:450-452`
  documents the class, and `demo/pages/styles/adw-style-demo-dialog.ui:851-853` uses it.
- `_colors.scss:276-278`: a selected row of a list is `--accent-bg-color` at 25 %, hovered 32 %,
  pressed 39 % (`$view_selected_color` and its two neighbours), set by `row:selected` in
  `widgets/_lists.scss:92-94` and `:83-88`. A boxed list keeps that colour: its own rules only
  exclude the selected row from hover (`:352`, `:592`), and `.boxed-list-separate` repeats it
  (`:578-579`). Only inside `.osd` is it `currentColor` at 10 % (`:68-70`). No rule adds anything
  to a selected list row under `prefers-contrast: more`; only `gridview > child:selected` gets an
  inset border there (`widgets/_views.scss:59-65`).
- `doc/style-classes.md:387-399`: a boxed list is meant to have `selection-mode` none.
- `adw-action-row.c:475`: `adw_action_row_add_prefix` makes the row's `.prefixes` box visible,
  and only removing the last prefix hides it again (`:524`). *Measured:* a title that starts
  12 px into the header box starts at 24 px as soon as the row has any prefix, even an invisible
  one or a revealer that is closed. With a visible `.selection-mode` check as the only prefix the
  check spans 12 to 46 px and the title starts at 58 px, so the stock gap between them is 12 px.
  The row stays 50 px high inside its padding.
- *Measured,* `.rich-list`: a closed `GtkRevealer` that is a child of the row's `box` still costs
  one `border-spacing` slot of 12 px. A revealer in the first column of a `GtkGrid`, holding the
  check with `margin-end` 12, is 0 px wide when closed and 46 px when open, and the content
  beside it does not move until it opens. A row whose content is lower than the check is 34 px
  high inside its padding, open or closed, because a revealer that slides sideways keeps its
  child's height. A row of three lines beside a 32 px avatar is 59 px inside its padding, 75 px
  in all.
- `gtkrevealer.c:122-138`: `effective_transition` swaps slide-left and slide-right in a
  right-to-left revealer. `:293`: a revealer that is not mapped jumps.
- `gtkactionbar.c:178-201`: `GtkActionBar:revealed` drives a revealer inside the bar, with the
  revealer's defaults. `adw-toolbar-view.c:736-749`: the top and bottom bars of an
  `AdwToolbarView` sit in revealers too. `adw-header-bar.c` has no transition of its own.
  `adw-view-switcher-title.ui:7` swaps a header bar's title by a crossfade.
- `gtklistbase.c:374-448`, `gtk_list_base_select_item (pos, modify, extend)`: with `extend` it
  acts on the range between the tracked anchor and `pos`. With `modify` as well the range takes
  the anchor's state: selected without touching the rest, or unselected (`:401-417`). Without
  `modify` it replaces the selection by the range. The anchor does not move (`:430-431`). Without
  `extend`, `modify` toggles `pos` and no `modify` replaces the selection by it, and both make
  `pos` the anchor (`:433-448`). The actions are `list.select-item (ubb)` (`:1333`),
  `list.select-all` (`:1344`), `list.unselect-all` (`:1355`). Arrow keys select and replace,
  with Ctrl they only move the focus, with Shift they extend (`:1204-1230`). Ctrl+A and Ctrl+/
  select all, Ctrl+Shift+A and Ctrl+\ unselect all (`:1370-1376`).
- `gtklistfactorywidget.c:438-476`: the row of a `GtkListView` selects on release through
  `list.select-item`, with Ctrl as `modify` and Shift as `extend` and no case for touch, and then
  activates when the list has `single-click-activate`. Its click gesture is in the bubble phase
  on the row. `:347-360`: the row offers `listitem.select (bb)`, which calls `list.select-item`
  with the row's own position, so a caller needs the row widget and no position. Space, alone or
  with Ctrl or Shift, toggles through it (`:384-397`). `gtklistitembase.c:97-104` sets
  `GTK_STATE_FLAG_SELECTED` and the accessible `selected` state on the row.
  `gtklistitemmanager.c:1385` keeps the rows in model order as children of the list.
- *Measured,* `GtkListView` with a `GtkMultiSelection`:
  `gtk_widget_action_set_enabled (list, "list.select-item", FALSE)` stops `list.select-item` and
  every row's `listitem.select`, and leaves `list.select-all` working.
  `gtk_widget_pick` and a walk to the list's direct child finds the row under a point.
  `listitem.select (TRUE, FALSE)` on that row toggles it. `(TRUE, TRUE)` from a selected anchor
  at 1 to row 2 gives {1, 2}, then to row 0 gives {0, 1, 2}: it adds and never takes away. From
  an anchor that is not selected it selects nothing.
- `gtklistview.c:1102`: the list is `multi-selectable` to assistive technology exactly when its
  model is a `GtkMultiSelection`. `gtkmultiselection.h:30`: that type is final.
  `gtkselectionmodel.h:77-97` is the whole interface.
- `gtklistbox.c`: a `GtkListBox` does not implement `GtkSelectionModel`. Its selection is its
  own: `gtk_list_box_select_row`, `gtk_list_box_unselect_row`, `gtk_list_box_get_selected_rows`
  (`gtklistbox.h:153-225`). `gtk_list_box_set_selection_mode` unselects every row on the way to
  `none` and updates `multi-selectable` (`:1195-1224`). In `multiple` a touch tap toggles and a
  plain click replaces (`:1969-1984`), but with `activate-on-single-click` a single press
  activates the row and neither happens (`:1958`). The keys are those of the list view
  (`:754-773`, `:1574-1584`). *Measured:* `select_row` does nothing in mode `none`, the row last
  selected is `gtk_list_box_get_selected_row`, and a row emits `state-flags-changed` with
  `GTK_STATE_FLAG_SELECTED` when it is selected and unselected.
- `gtkwindow.c:6721-6733`, `:6889-6894`: `:active` is set on the widget under a press and on
  every ancestor when the implicit grab begins and cleared when it ends. No gesture's claim or
  denial touches it, so a pressed row looks pressed until the finger lifts.
- `gtklistbase.c:1446-1476`: a list view's rubberband scrolls at the edge by
  `(30 − distance to the edge) / 3` px per frame inside a strip of 30 px (`SCROLL_EDGE_SIZE`,
  `:1443`), from a tick callback that sets the adjustment (`:1381-1396`), so 10 px a frame at
  the edge itself. Past the edge the same formula keeps growing. The adjustment clamps the
  value. Nothing reads `gtk-enable-animations` there.
- HIG `patterns/containers/selection-mode.rst`: at least three actions (`:17`). A long press
  selects on a touchscreen (`:23`). The mode is active when one or more items are selected
  (`:24`). A click anywhere on an item toggles it (`:26`). The header bar shows a cancel button
  and its heading the number of selected items (`:27`). An action bar at the bottom holds the
  actions (`:28`). Its API reference names `GtkActionBar` and `.selection-mode`, and no widget.
- Adwaita's icon theme has `selection-mode-symbolic` and `edit-select-all-symbolic`.
- docs/haptics.md: `selection` is 7 ms and `long-press` 100 ms in feedbackd's quiet profile, and
  the client does not limit its rate.
- `gtklistbox.c:3360-3411`: when the keyboard focus moves onto a row that did not have it,
  `gtk_list_box_row_focus` calls `gtk_list_box_row_set_focus` (`:3388`, `:3411`, defined at
  `:3349`), which is `gtk_list_box_update_selection (box, row, FALSE, FALSE)`. In `multiple` that
  unselects every row and selects this one (`:1799-1871`). *Measured:* with rows 1 and 3
  selected and the focus on a button above the list, Tab leaves row 3 selected alone.
  `gtk_widget_grab_focus` on a row changes nothing. The window's `notify::focus-widget` arrives
  before the selection is replaced. `gtk_list_box_row_set_selectable (row, FALSE)` there makes
  `update_selection_full` return early (`:1810`), and setting it TRUE again from an idle at
  `G_PRIORITY_HIGH`, with `gtk_list_box_select_row` if the row had been selected, leaves rows 1
  and 3 selected and emits `selected-rows-changed` once, with the selection unchanged.
- `gtklistbox.c:1832-1848`: an extending selection in a `GtkListBox` first unselects every row
  and then selects the range from the row last selected, so it replaces where the list view's
  `modify` and `extend` adds. `gtk_list_box_move_cursor` (`:3164`) moves the cursor and changes
  the selection only without `modify` (`:3287-3288`). *Measured:* a handler on `move-cursor`
  (`:726`) that stops the emission and emits it again with `modify` TRUE makes every movement
  key move the focus and nothing else. Ctrl+Space is `toggle-cursor-row` (`:755`). Plain Space
  activates the row.
- `gtklistbase.c:425-426`: `list.select-item` with `extend` and no tracked anchor falls through
  to the single case. *Measured,* `GtkListView` with `list.select-item` disabled: the arrow
  keys, Home, End and Page Down move the focus and select nothing, Ctrl+A selects all 30 items
  and Ctrl+Shift+A unselects them. Enabling the action for the length of one
  `gtk_widget_activate_action (row, "listitem.select", "(bb)", …)` and disabling it again
  selects through the stock path. `gtk_widget_grab_focus` on a row selects nothing.
  `gtklistfactorywidget.c:376` binds Return and the two Enter keys to the row's activation.
- `widgets/_lists.scss:129-133`: the `header` box of an `AdwActionRow` has 12 px of margin on
  both sides and `border-spacing` 6 px. Its `.prefixes` box has `border-spacing` 6 px (`:156`)
  and 6 px of margin towards the title (`:165`). *Measured,* with the header's start margin set
  to 0, 12 px of start margin on the check inside a closed slide-right revealer that is the
  first prefix, and 6 px of start margin on the prefix after it: closed, the title starts at
  12 px and a 32 px avatar at 12 px, exactly as in a row without the revealer. Half open the
  revealer is 23 px wide. Open, the check spans 12 to 46 px and the title or the avatar starts
  at 58 px. Right to left it mirrors. The row stays 50 px high.
  Beside a 32 px avatar the title starts at 56 px with the check closed, as without one, and at
  102 px with it open.
- `widgets/_lists.scss:103-110`: a `.rich-list` row has `padding: 8px 12px`, a minimum height
  of 32 px and `border-spacing` 12 px on a `box` that is its direct child. A plain list row has
  2 px of padding (`:17`).
- `gtkactionbar.c:202`: the revealer of a `GtkActionBar` slides up.
- `adw-navigation-view.c:2120-2122`: `AdwNavigationView` pops on Escape and on the Back key.
- `gtkaccessible.c:1413-1432`, `gtk_accessible_should_present`: a widget with the role `none`
  or `presentation`, or with the accessible state `hidden`, is not presented to assistive
  technology.
- `gtklistfactorywidget.c:482-498`: with `single-click-activate` the row of a `GtkListView`
  selects itself through `list.select-item` as soon as a pointer is over it. With the action
  disabled it does not.
- `gtksearchbar.c:359-364`: `GtkSearchBar:key-capture-widget` is the stock name for a widget of
  the app's whose key events another object also listens to.
- `a11y/gtkatspicontext.c:677-688`: the children handed to assistive technology leave out every
  child that `gtk_accessible_should_present` refuses, and nothing below such a child is visited.
- `adw-navigation-view.c:666-676`: `AdwNavigationPage:can-pop` FALSE turns off the shortcuts and
  gestures that go back and removes the back button from an `AdwHeaderBar`. The view then stops
  Escape and the Back key without popping (`:1150-1152`).
- *Measured,* large text at 200 % (`gtk-xft-dpi` doubled): the `.selection-mode` check stays
  34 × 34 px. Inside its padding a plain row with a check is 36 px high where it was 34 px, a
  one-line `.rich-list` row 36 px where it was 34 px, a three-line one beside a 32 px avatar
  112 px where it was 59 px, and an `AdwActionRow` with a subtitle 81 px where it was 50 px.
  With its padding the plain row is 38 px high at 100 % and the one-line `.rich-list` row 50 px.
- *Measured:* Tab into a `GtkListView` whose `list.select-item` is disabled focuses an item and
  changes no selection.
- `_colors.scss:273-274`: a hovered row of a list is `currentColor` at 4 %, a pressed one at
  8 % (`$view_hover_color`, `$view_active_color`), set on `row.activatable` in
  `widgets/_lists.scss:83-88`.
- `gtklistbox.c:1203-1216`: `gtk_list_box_set_selection_mode` unselects every row when the new
  mode is `none` or the old one was `multiple`, and writes `multi-selectable` for assistive
  technology (`:1218-1220`).
- `gtklistbase.c:1373-1376`: a list view binds Ctrl+A and Ctrl+/ to `list.select-all` and
  Ctrl+Shift+A and Ctrl+\ to `list.unselect-all`. `gtklistbox.c:767-774`: a list box binds
  Ctrl+A and Ctrl+Shift+A only.
- `gtklistitembase.c:104`: the row of a list view writes its accessible `selected` state itself,
  TRUE or FALSE. `gtklistbox.c:3617-3623`: a row of a list box has that state only while the
  list's `selection-mode` is not `none` and the row is selectable.
- `gtklistbox.c:863-877`: `gtk_list_box_get_row_at_y` returns a row only for a y inside that
  row's own height. A header is outside it and gives no row.
- `gtkeventcontrollerprivate.h:90`: the class structure of `GtkEventController` is private, so a
  library outside GTK cannot derive a controller. An object that adds stock controllers to a
  widget is what is left.
- `gtkwidget.c:2527-2531`, `gtkeventcontroller.c:250`: a widget class's key bindings run from a
  shortcut controller in the bubble phase. A key controller in the capture phase on a widget
  below sees the key first. `AdwNavigationView` binds Escape and Back that way
  (`adw-navigation-view.c:2120-2122`).
- `po/de.po:468-472`: a count in a sentence is a plural string with both German forms. No string
  under `src/` is a plural yet, so the first one adds `g_dngettext ("priel", …)`.
- HIG `selection-mode.rst:23`: outside the mode an item is also selected by a secondary click.
- `gtklistbox.c:963`: `gtk_list_box_select_all` returns at once unless the mode is `multiple`.
- `gtkwidget.c:12035`: `gtk_widget_add_controller` takes ownership of the controller, so a widget
  holds what is attached to it and not the other way round.

## Section headers (read for P55)

Read on 2026-11-28 for `pinned-header.md`. Stylesheet and libadwaita lines are `42f647ff`, GTK
lines are `d706775788` (4.23.2-118), HIG lines are `97028ea`. *Measured* means a prototype of
stock widgets under `dev/headless-run` at 360 px wide with libadwaita 1.10.0 and GTK 4.24.1.

- `widgets/_lists.scss:40-45`: `listview > header` extends `.heading` (weight 700,
  `_labels.scss:55-57`) and has 2 px of padding, 18 px above and 6 px below. `.rich-list > header`
  has 12 px at the sides (`:113-116`), a `.rich-list` row `padding: 8px 12px` and
  `min-height: 32px` (`:104-106`). *Measured:* a header is 42 px high in a plain, a `.rich-list`
  and a `.navigation-sidebar` list and 60 px at 200 % text. Rows are 22, 48 and 36 px.
- `listview` and `list` paint `--view-bg-color` (`_lists.scss:5-8`). `.navigation-sidebar` is
  transparent (`_sidebars.scss:113-116`) and has 6 px of padding above and 4 px below
  (`:149-150`, `$menu_margin` at `_common.scss:11`). `.sidebar-pane` paints `--sidebar-bg-color`
  and sets `--shade-color` to `--sidebar-shade-color` (`_sidebars.scss:1-10`).
- `.boxed-list` and `.boxed-list-separate` are rules on `list`, the node of `GtkListBox`
  (`_lists.scss:520`, `:556`). A `GtkListView` has no boxed form. A preferences group puts 6 px
  between its title and its list (`_preferences.scss:6-9`). The HIG names the boxed list for "a
  short list" (`patterns/containers/boxed-lists.rst:9`) and has no page on section headers.
- The undershoot, `_drawing.scss:61-70`: `box-shadow: inset 0 1px` of `--shade-color` at 75 % and
  a gradient of the same colour to transparent over 4 px. Under `prefers-contrast: more` the line
  is `$border_color`, `currentColor` at `--border-opacity` (`_colors.scss:263`). The scrolled
  window draws the node 40 px high (`gtkscrolledwindow.c:199`) at its inner upper edge while the
  value is above `lower` (`:2104-2110`), and only with the class `undershoot-top`
  (`_scrolling.scss:150-166`).
- Header factories, public: `gtk_list_view_set_header_factory` and `_get_header_factory`
  (`gtklistview.h:61`, `:65`, since 4.12). `GtkListHeader` has `item`, `start`, `end`, `n-items`
  and `child` and nothing else (`gtklistheader.h:31-47`). `gtk_section_model_get_section`
  (`gtksectionmodel.h:60`). `GtkGridView` has no header factory. Nothing public gives a header's
  position or the range of rows on screen.
- Header factories, private: `gtk_list_header_new` (`gtklistheaderprivate.h:42`),
  `gtk_list_item_factory_setup` (`gtklistitemfactoryprivate.h:60`) and the factory's class
  (`:33`). A `GtkBuilderListItemFactory` has no signal. A `GtkSignalListItemFactory` has `setup`,
  `bind`, `unbind` and `teardown` (`gtksignallistitemfactory.c:160-245`).
- The header's widget has the CSS name `header` and the role `GTK_ACCESSIBLE_ROLE_ROW_HEADER`
  (`gtklistheaderwidget.c:242-243`). It is a direct child of the list, in model order
  (`gtklistitemmanager.c:1337-1339`).
- The list hides a child that is more than 10 px outside the view and does not allocate it
  (`gtklistbase.c:48`, `:1549-1550`), and clips itself (`:2072`). It keeps at most 200 rows as
  widgets (`gtklistview.c:37`).
- `GtkSliceListModel` is a `GtkSectionModel` and passes `sections-changed` on
  (`gtkslicelistmodel.c:176`, `:140-165`).
- A scrolled window puts no viewport around a child that is a `GtkScrollable`
  (`gtkscrolledwindow.c:4365-4372`) and takes the child's border from its content
  (`:2901-2917`), as `GtkColumnView` uses for its column titles (`gtkcolumnview.c:279-291`).
- `GtkWindow:focus-widget` notifies (`gtkwindow.c:1110`). `gtk_root_get_focus` is `gtkroot.h:43`.
- An accessible with the state `hidden` is not presented (`gtkaccessible.c:1413-1443`,
  `a11y/gtkatspicontext.c:683`, `:732`, `:2129`).

## Composer (read for P41)

Read on 2026-12-04 for `composer.md`. Stylesheet and libadwaita lines are `42f647ff`, GTK lines
are `d706775788` (4.23.2-118). *Measured* means stock widgets under `dev/headless-run` at 360 px
wide with libadwaita 1.10.0 and GTK 4.24.2, font Adwaita Sans 11.

- `GtkEntry`: `min-height: 34px`, 9 px of padding at the sides, the button radius, a focus ring on
  `:focus-within` (`widgets/_entries.scss:4-7`, `:17`). Its placeholder extends `.dimmed`
  (`:20-22`), and a disabled entry is `filter: opacity(var(--disabled-opacity))` (`:40`).
  `GtkText` shows the placeholder while the buffer is empty and no preedit is in progress
  (`gtktext.c:3791-3800`).
- `GtkTextView` has no `placeholder-text` property (*measured* with
  `g_object_class_find_property`; `GtkEntry` has one). Its role is
  `GTK_ACCESSIBLE_ROLE_TEXT_BOX` (`gtktextview.c:1949`) with `multi-line` TRUE (`:2099-2102`),
  `accepts-tab` defaults to TRUE (`:2043`), and it emits `preedit-changed` (`:1531`). It accepts
  `GTK_ACCESSIBLE_PROPERTY_PLACEHOLDER` (`gtkenums.h:1635`, *measured*).
- `textview.inline` is transparent and inherits its colour, also when disabled
  (`widgets/_views.scss:20-37`).
- *Measured:* a line of a text view is 18 px at 100 % text and 35 px at 200 %
  (`gtk_text_view_get_line_yrange`); a fresh Pango layout of the same widget reports 36 px at
  200 %. A one-line label is 18 px, a `.caption` label 17 px, both doubled at 200 %. A circular
  icon button is 34 × 34 px at both scales.
- `button.suggested-action` is filled with `--accent-bg-color` and coloured `--accent-fg-color`
  (`widgets/_buttons.scss:220-228`). `button.destructive-action` is `--destructive-color` on 15 %
  of `currentColor`, 20 % hovered and 35 % pressed (`:10-12`, `:183-193`).
- The focus ring: `outline` 2 px, offset minus its width unless given, of `--accent-color` at
  50 %, 80 % under `prefers-contrast: more` (`_drawing.scss:12-27`, `_colors.scss:260-261`,
  `:307-308`), moving with `$focus_transition`, 200 ms `$ease-out-quad` (`_common.scss:3-5`). A
  card has it at offset −1 px (`widgets/_misc.scss:223`). A row whose focus is on a descendant
  draws it by the class `focused` (`widgets/_lists.scss:277`), which `AdwEntryRow` sets while its
  text has the focus (`adw-entry-row.c:132-154`).
- `GtkScrolledWindow` adds the scrollbar's minimum size to its request for the policies
  `ALWAYS` and `AUTOMATIC` (`gtkscrolledwindow.c:933-936`, `:1947-1955`); the slider's minimum
  length is 40 px (`widgets/_scrolling.scss:2`). *Measured*, an empty text view inside with
  `propagate-natural-height`: minimum and natural height 58 px under `AUTOMATIC` and `ALWAYS`,
  with and without overlay scrolling; 18 and 18 under `NEVER`; 0 and 18 under `EXTERNAL`.
- `.toolbar { padding: 6px }` is `widgets/_toolbars.scss:92`.
- *Measured* in the icon theme: `go-up-symbolic`, `process-stop-symbolic` and
  `mail-send-symbolic` exist; `send-symbolic`, `arrow-up-symbolic`, `paper-plane-symbolic` and any
  `-rtl` variant of the first and third do not.
- The vocabulary has no minimum size for a touch target. Adwaita's own answer is the 34 px button.

## Chip and pane (read for P87)

Read on 2026-12-04 for `filter-chip.md` and `adaptive-pane.md`. Stylesheet and libadwaita lines
are `42f647ff`, GTK lines are `d706775788` (4.23.2-118), HIG lines are the `developer.gnome.org-hig`
sources. *Measured* means stock widgets under `dev/headless-run` with libadwaita 1.10.0 and GTK
4.24.2, font Adwaita Sans 11.

- A raised button: `min-height: 24px`, `min-width: 16px`, `padding: 5px 10px`, bold, the button
  radius (`widgets/_buttons.scss:19-24`). Its fill is 10 % of `currentColor`, 15 % hovered, 30 %
  pressed, 30 % `:checked`, 35 % checked and hovered, 40 % checked and pressed (`:1-6`, `:28-55`),
  with a 1 px inset `$border_color` under high contrast (`:31-33`). `.text-button` has 17 px at
  the sides (`:72-75`). Disabled is `filter: opacity(var(--disabled-opacity))` (`:58-64`).
- The pill family: `.pill` is `padding: 10px 32px; border-radius: 9999px` (`:322-326`),
  `.circular` is 34 × 34 px, `padding: 0`, `border-radius: 9999px` (`:312-320`). There is no pill
  at the stock button height.
- An opaque button (`%opaque_button`, which `.suggested-action` extends): no shadow, hover
  `image(color-mix(in srgb, currentColor 10%, transparent))`, pressed `image(RGB(0 0 6 / 20%))`,
  and the outer focus ring, `$outer: true, $offset: 1px` (`:155-178`, `:220-228`). The focus-ring
  mixin rests an outer ring at its offset plus 4 px (`_drawing.scss:12-27`).
- `GtkToggleButton`: role `GTK_ACCESSIBLE_ROLE_TOGGLE_BUTTON` (`gtktogglebutton.c:334`), state
  `GTK_ACCESSIBLE_STATE_PRESSED` (`:273`, `:447`), CSS node `button.toggle` (*measured*).
  `GtkButton` activates on Return and Space (`gtkbutton.c:333-336`).
- `AdwTab`'s close button is `flat`, `can-focus` FALSE, with a tooltip (`adw-tab.ui:71-81`): the
  precedent for a button that takes no focus inside a focusable item.
- *Measured* chip, a toggle button with `padding: 5px 12px` and the pill radius: 34 px high at
  100 % text, 46 px at 200 %; a circular button stays 34 × 34 px at both.
- `AdwWrapBox` (since 1.7): node `wrap-box`, role GROUP (`adw-wrap-box.c:503`), `child-spacing`
  and `line-spacing` default 0 (`:285`, `:393`) and do not follow CSS `border-spacing`,
  `wrap-policy` defaults to `ADW_WRAP_NATURAL` (`:492`). *Measured* in RTL with that policy: a
  child wider than the line is placed outside the window (x 348 of 360); `ADW_WRAP_MINIMUM` is
  right in both directions.
- *Measured:* a `GtkBox` in a `GtkScrolledWindow` with the horizontal policy `EXTERNAL` squeezes
  ellipsizing children to their minimum unless the viewport's `hscroll-policy` is `NATURAL`.
- The HIG has no chip or tag pattern. A toggle button is for a binary mode where space is short
  (`patterns/controls/buttons.rst:22-35`). A utility pane sits at the end, may be transient,
  overlaps the main view when width is short, toggles on F9, and is an `AdwOverlaySplitView`
  (`patterns/containers/utility-panes.rst`). The smallest desktop is 1024 × 600 px, the phone
  360 × 294 px (`guidelines/adaptive.rst:25-27`).
- `AdwBreakpoint` (since 1.4): conditions `min-width`, `max-width`, `min-height`, `max-height`
  in `px`, `pt` or `sp` (`adw-breakpoint.c:459-529`, `:710-765`), compared inclusively
  (`:191-197`); of several that hold, the one added last applies (`adw-breakpoint-bin.c:49`,
  `:432`). *Measured* with 600 sp and 1024 sp: 599, 600, 1023 and 1024 px fall as written; at
  200 % text a 1024 px window is 512 sp.
- The size classes, from `@gjsify/adwaita-extended`'s `size-class.ts` and not from libadwaita:
  compact under 600 sp, medium 600 to 1023 sp, wide from 1024 sp. libadwaita has no named classes.
- `AdwDialog` (since 1.5): role `GTK_ACCESSIBLE_ROLE_DIALOG` (`adw-dialog.c:1290`),
  `content-width` and `content-height` default −1 (`:1110-1128`), `presentation-mode` `AUTO`,
  `FLOATING` or `BOTTOM_SHEET`; `AUTO` is a bottom sheet at `max-width: 450px` or
  `max-height: 360px` (`:24-25`, `:464-465`). Its sheet is an `AdwBottomSheet` with
  `min-natural-width` 360, not full width, no drag handle (`:512-523`). Escape closes it
  (`:633`). Stock widths: about dialog 360, shortcuts 600, preferences 640. Radius
  `$dialog_radius`, 15 px (`widgets/_dialogs.scss:77`).
- `AdwDialog` measures its child when it gets it and when `content-width` or `content-height` is set,
  and keeps the result as the natural size (`set_content_size`, `update_natural_size`). With
  `follows-content-size` the natural size is the child's at any time, for both directions, and
  `content-width` has no effect (`:366-383`). *Measured* with 1.10.0: a child that grows from 289 to
  344 px changes nothing without it, and the sheet with it.
- `AdwDialog:default-widget` does not hear Enter by itself. The dialog answers the key with the
  window's signal `activate-default` (`activate_default_cb`), which takes the window's default widget
  (`gtk_window_real_activate_default`), and it stops the key there. The dialog's own is behind the
  action `default.activate`, which `gtk_widget_activate_default ()` finds first. Entries call that when
  they have `activates-default` (*measured* for #36: Return on a focused number did nothing).
- The floating dialog: scale from 0.8, spring (0.62, 1, 500), damping 1.0 and a fade under reduced
  motion; 20 px kept above and below up to a 720 px window, 30 px at the sides
  (`adw-floating-sheet.c:22-33`, `:76-92`, `:482`).
- `AdwBottomSheet`: 30 px kept at the top up to a 720 px high window, 120 px at 1440
  (`adw-bottom-sheet.c:27-30`); the sheet is its content's natural height up to that (`:623`).
  Defaults: `full-width`, `show-drag-handle`, `modal`, `can-close` all TRUE (`:853-960`). It
  stores the focus on opening and restores it on closing (`:1715-1765`). The drag handle is
  54 × 6 px with a 15 px margin (`widgets/_bottom-sheet.scss:18-24`), and a header bar in a sheet
  with a handle hides its title (`adw-header-bar.c:482-486`). A mouse can drag the sheet only with
  a handle or a bottom bar (`adw-bottom-sheet.c:455-457`).
- *Measured:* changing an open `AdwDialog`'s `presentation-mode` keeps the focus widget and the
  child mapped, emits no `closed`, and takes one frame. A dialog whose child is removed and that
  is force-closed stays mapped for 60 to 120 ms; made invisible first, it is unmapped at once.
- `AdwOverlaySplitView`: sidebar 180 to 280 sp at a fraction of 0.25
  (`adw-overlay-split-view.c:946-1090`), spring (1, 0.5, 500) (`:1165`), Escape (`:1148`). It
  sets `sidebar-pane` on its sidebar and
  `end` when that is at the end (`:737`, `:1529`); `.sidebar-pane` draws a 1 px inset border on
  its inner edge, `$border_color` under high contrast (`widgets/_sidebars.scss:21-37`).
  *Measured:* revealing a sidebar that was built hidden logs
  `gtk_widget_size_allocate(): attempt to allocate AdwBin … with width` `INT_MIN` plus the view's
  width in about a third of runs, nested or not; the final layout is right.
- *Measured:* a header bar in a toolbar view is 46 px with its flat or stock close button
  34 × 34 px, 6 px from the top and the end edge, inline, in a dialog and in a sheet.

## Time picker (read for P101)

Read 2026-12-23. libadwaita's plan for a time picker, libadwaita#1001, has a drawing and no code, and
points at GNOME Settings, whose editor (`panels/common/cc-timelike-*` on `main`) is therefore the
source for the look. No value was added.

- **Digits:** 32 pt, weight 300, tabular figures (`cc-timelike-entry.c`, set as Pango attributes).
- **Separator:** U+2236 RATIO between hours and minutes (`cc-timelike-entry.c`).
- **Arrows:** `go-up-symbolic` and `go-down-symbolic` in flat circular buttons, 6 px from the field
  (`cc-timelike-editor.blp`). They step by one and go round.
- **AM and PM:** libadwaita#1001 draws a flat vertical `AdwToggleGroup`; Settings has one button that
  switches.
- **The field:** the node `entry`: at least 34 px high, 9 px of padding at the sides, radius 9 px, 10 %
  of `currentColor`; a 1 px inset border under high contrast; the focus ring by `:focus-within`.
- **The selected number:** `selection:focus-within`, 30 % of the accent colour (`_common.scss`, "Text
  selection").
- **A held arrow:** GTK's long press, 500 ms, then a step every 50 ms (`gtkspinbutton.c`,
  `TIMEOUT_REPEAT`).
- **A press on a control inside a scroller:** `GtkRange` claims a press on its slider at once, without
  waiting for a direction (`gtkrange.c`, `gtk_range_drag_gesture_begin`).
- **The on-screen keyboard:** an input method context that gets the focus sends
  `zwp_text_input_v3.enable` (`gtkimcontextwayland.c`, `gtk_im_context_wayland_focus_in`).
- **Reused:** the scroll preset's fling, the band with `c` = 0.55 ("Scrolling"), the navigation spring
  ("Springs").

## Menu sheet (read for #20)

Read 2026-12-24, libadwaita `42f647ff`, GTK `d706775788`. No value was added.

- `AdwPreferencesPage`: `margin: 24px 12px` around its groups and 24 px between them
  (`widgets/_preferences.scss:1-4`). `AdwPreferencesGroup`: 6 px between heading and list, and 6 px
  more under the heading (`:6-13`). Its list is a `GtkListBox` with `.boxed-list` and no selection,
  and Up or Down at its end goes on to the next widget (`adw-preferences-group.ui`).
- A menu item is a check when its action's state is a boolean and it has no target, and a radio when
  it has a target and the action a state (`gtkmenutrackeritem.c`, `gtk_menu_tracker_item_action_added`).
  It is insensitive when the action is missing, disabled or takes another type of target.
- `hidden-when`: `action-missing`, `action-disabled`, `macos-menubar` (`:101-103`, `:251-283`).

## Section sheet (read for #42)

Read 2026-12-24, libadwaita `42f647ff`, GTK `d706775788`. No colour was added.

- A text button has 17 px padding at each side (`widgets/_buttons.scss:72-75`), so a single letter
  makes it 50 px wide (*measured*). 48 px is the touch target the library uses elsewhere.
- `gtk_list_view_scroll_to` with `GTK_LIST_SCROLL_FOCUS` gives a row the focus without selecting it.
- `gtk_drop_down_new` takes its expression over (`gtkdropdown.c`), and an expression that has no value
  for an item returns FALSE from `gtk_expression_evaluate`.

## Popover with content (read for #21)

Read 2026-12-24, GTK `d706775788`. No value was added.

- `GtkPopover` with `autohide` moves the focus to its first control when it shows, and keeps Tab inside
  (`gtkpopover.c:1124-1195`). Without a control and without a focus in the window it logs a critical
  warning, from `gtk_widget_is_ancestor` with NULL (`:1149`). A focus on the popover itself avoids it.
- `gtk_popover_popdown` focuses the popover's parent, a hidden popover does not (`:2445-2493`). Escape is
  the first, a press outside the second.
- `closed` comes at the end of hiding, however it was hidden (`:1197-1204`).
- 8 px of padding in `popover > contents` (`widgets/_popovers.scss`).

## Touch targets (read for #50)

Read 2026-12-25, libadwaita `42f647ff`, GTK `d706775788`.

- A button is 24 px and 5 px of padding, 34 px, radius 9 px (`widgets/_buttons.scss`), and a header bar
  has 6 px of padding above it and 6 px between two (`widgets/_header-bar.scss`). No widget has a
  target larger than what it shows, and the HIG names no size (`guidelines/pointer-touch.rst`).
- The focus ring is an outline of 2 px at -2 px, and at 1 px around `.suggested-action` and `.opaque`
  (`_drawing.scss`, `focus-ring`).
- GTK picks a widget by its border box with its rounded corners.
- A `GtkMenuButton` with `.suggested-action` or `.opaque` is filled itself; its button is transparent.
- Corners inside a border: see "A bug in GTK that shapes this" in [touch-targets.md](touch-targets.md).

## Additions (Priel's own values)

Adwaita has no answer for some phone motion and feedback. Since 2026-11-30 Priel may add a value
there, in exactly two places: a look value (radius, opacity, colour, CSS transition duration) as a
`--priel-*` variable in `src/stylesheet/tokens.css`, a motion value as a field of the Adwaita
preset in `src/priel-adwaita-preset.c`. Each gets a row here and a V row in werkstatt's
upstream-candidates log. Never a palette colour, a new font or a new radius family.

| Value | Where | Why | Source |
|---|---|---|---|
| Fling curve, friction 0.015, velocity estimate, press delay 150 ms and flash 64 ms | scroll preset | Adwaita scrolls with GTK's kinetic scrolling, which does not stick under the finger | Android, see "Scrolling (read for P32)"; the press delay is iOS's content-touch delay, since Android's 100 ms tap timeout lit rows on the 6T (a finger rests ~130 ms before it moves) |
| End-of-list spring: damping ratio 0.98, stiffness 608, mass 1 | `edge_spring_ratio`, `edge_spring_stiffness` | the navigation spring (1, 1, 1000) snaps back too hard for a list end | libspongy, Android's natural frequency 24.657 (P78) |
| Back-swipe strip 32 px | `edge_strip_px` | a row swipe and the back swipe need a boundary | Android and iOS, decision 0001 rule 2 |
| Touch target 44 px in a header bar | `.priel-touch`, `touch-targets.css` | Adwaita's buttons are 34 px for the eye and for the finger | iOS, 44 pt (#50) |
| Tile press scale 0.96 | `--priel-press-scale`, rule `.priel-tile:active` | a picture tile has no background to tint and no Adwaita press, so a thumb gets no sign the tile took the touch; dropped under reduced motion | iOS and Android press feedback, behaviour only (P82) |
| Tile press dim 0.85 | `--priel-press-dim` | the dim of a tile, where a card takes an 8 % overlay (stock `.card.activatable:active`, kept as is) | as above |
| Press transition 100 ms | `--priel-press-duration` | half of Adwaita's 200 ms state change, so the tile is back before the viewer it opens has moved | as above |
| Large title fade 16 px | `large_title_fade_px` | Adwaita has no large title; the header bar's own title fades in over the last 16 px of the large one leaving, following the scroll both ways, a hard switch under reduced motion | iOS large title, behaviour only (P83) |
| Scroll to a position on the navigation spring (1, 1, 1000) | `PRIEL_SCROLL_MOTION_SCROLL_TO`, no new value | a tap on the header bar needs a scroll that is neither a fling nor a settle; it reuses the page-push spring and jumps under reduced motion | iOS status-bar tap, Android (P83) |
| Index strip width 28 px | `--priel-index-strip-width` | a rail for a thumb on the trailing edge, narrower than Adwaita's 34 px button | iOS and Android contact lists (P83) |
| Index bubble 64 px | `--priel-index-bubble-size` | the letter under the finger, large enough to read past a thumb; an `.osd` `.title-1` label | as above |
| Index bubble transition 100 ms | `--priel-index-bubble-duration` | half of Adwaita's 200 ms state change, dropped under reduced motion | as above |
| Dismiss commit distance 144 px | `dismiss_arm_px` | the drag that takes a full-screen viewer away moves the picture 1:1, and Adwaita has no vertical dismiss to take a distance from; twice `arm_px`, and a field of its own because `band_arm_px` is travel under a band that has to uncover an indicator | the demo's Photos viewer, 148 px at 740 (P57) |
| Dismiss fade distance 288 px | `dismiss_fade_px` | the backdrop of a full-screen viewer fades over twice the dismiss commit distance, so it is half way where a release begins to commit and finished inside the travel a thumb makes; Adwaita has no gesture that reveals what is behind a surface | iOS and Android photo viewers, the demo's Photos viewer (P57) |
| Zoom maximum 4× fit | `zoom_max` | Adwaita has no zoomable content; past 4× a phone shows interpolation | VibeOS Software's hand-written viewer, `software/src/sw-viewer.h` (the P57 survey), and the demo's Photos viewer, `ZOOM_MAX` (P57) |
| Double-tap zoom 2.5× fit | `zoom_double_tap` | a double tap exists to read what is in the picture, so it lands near the maximum and not at the geometric middle of the range, leaving the pinch something above it | iOS and Android photo viewers, the Photos viewer's `ZOOM_DOUBLE` (P57) |
| Zoom key step ×1.5 | `zoom_key_step` | the step of a key, a zoom button and Ctrl with the wheel: small enough to aim with, so four presses cross the range from fit to 4× | GTK's stepped Ctrl bindings, the Photos viewer's keys (P57) |
| Zoom band extent ¼ | `zoom_band` | how far past either zoom limit the rubber band can reach, as a ratio: 5× above the 4× maximum and 0.8× below fit, the latter `AdwFloatingSheet`'s `MIN_SCALE`; the curve and its 0.55 are the existing `ebb_rubber_band` and `rubber_band_c` | iOS and Android photo viewers, behaviour only (P57) |

## Variants and how to produce them

| Variant | Mechanism |
|---|---|
| dark | `./dev/headless-run --dark` (`ADW_DEBUG_COLOR_SCHEME=prefer-dark`) |
| high contrast | `ADW_DEBUG_HIGH_CONTRAST=1` — `--dark` is **not** high contrast |
| RTL | tests: `gtk_widget_set_default_direction (GTK_TEXT_DIR_RTL)`; screenshots: `GTK_DEBUG=invert-text-dir`. There is no `GTK_TEXT_DIR` environment variable |
| large text, 200 % | `GtkSettings:gtk-xft-dpi = 2 × 96 × 1024`. There is no `GDK_DPI_SCALE` in GTK 4 |
| reduced motion | `GtkSettings:gtk-interface-reduced-motion = GTK_REDUCED_MOTION_REDUCE` |
| animations off | `GtkSettings:gtk-enable-animations = FALSE` |

`dev/headless-run` uses the in-memory GSettings backend, so a variant is set by environment or by
the process itself, never through `gsettings`.
