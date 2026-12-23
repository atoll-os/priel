# `PrielRefreshView`, specified

The spec for pull to refresh. P21 builds the widget from it and chooses nothing: no distance, no
transition, no string. A gap here means stop and report.

Written 2026-11-25 by `paid-opus` with Fable (plan phase P20). Values come from
[adwaita-vocabulary.md](adwaita-vocabulary.md), the mechanism from
[decision 0002](../decisions/0002-refresh-feasibility.md). Numbers marked *measured* come from
renders under `dev/headless-run` on this day: the references below, and a stand-in built from the
node tree and the stylesheet of this file, which equals all nine moving references pixel for
pixel in light, dark, high contrast and high contrast dark.

## The widget in one paragraph

The view lays a **gap** above its child. A finger that pulls down at the top of the list opens the
gap and uncovers an **indicator** that lies still beneath the list's upper edge. While the finger
pulls, the indicator is the refresh icon, the one the header-bar button for the same action
carries. Past 144 px of finger travel the icon goes to full strength and a release refreshes. The gap then settles
at 48 px, the icon gives way to an `AdwSpinner`, and the gap closes when the app says the work is
done. Only the content ever moves. The indicator does not travel, turn or grow.

One case has no gap. When the app starts a refresh while the content is scrolled, no row moves and
the spinner floats over the content instead, see "Floating indicator".

## Geometry

| Decision | Value | Reason |
|---|---|---|
| What moves | the child, allocated at `y = gap` with the height `view height − gap`, never below its minimum height | A child that was only shifted would lose its last 48 px while refreshing, and the end of the list could not be reached. The spike moved the list the same way and kept every frame (0002, the fling row) |
| Request | the child's. The gap adds nothing | A refresh must not resize a window |
| Gap while pulling | `travel (pull)`, below, rounded to whole pixels | `AdwBottomSheet` rounds every position (`adw-bottom-sheet.c:630`) |
| Arm distance | 144 px of finger travel at every window size and text scale | One number on the thing the person moves: twice the preset's `arm_px`, read from `band_arm_px`. Under the band it uncovers 62 to 72 px of gap, so the whole icon is there before anything arms (`end-of-content.md`, "Arming") |
| Holding gap | 48 px, which is the indicator's natural height with its margins | 12 + 24 + 12, all spacing steps, and within 2 px of a header bar. C measures the indicator and never holds the number |
| Indicator box | 24 × 24 px, 12 px above and below, centred in the view's width | See "Indicator" |
| Clip | the indicator is clipped to the gap | See `uncovering-boxed`: a boxed-list page is transparent above its list, and without the clip the lower half of the icon shows through the page margin |

### Resistance

`pull` is the finger's downward travel since the claim. The travel up to the claim is swallowed,
as `AdwSwipeTracker` does (`adw-swipe-tracker.c:743`), so nothing jumps when the gesture starts.

```
travel = ebb_rubber_band (0.55 × pull, 1 / D) = 0.55 × pull × D / (D + 0.55 × pull)
```

`D` is the view's height, read each frame. This is the band of `scroll-view.md`, the only curve at
any end (amended by `end-of-content.md`): 0.55 is the preset's `rubber_band_c`, not a literal in the
widget. The scroll view no longer shares it (P78, `end-of-content.md`): the gap keeps the band because the soft edge curve is too small to uncover the 48 px hold.

Why no wall at the arm distance: the answer to "how far is left" is the icon, which reaches full
strength and ticks where the pull arms. The stiffening the old formula added there was never
visible at the top of a list whose other end was elastic.

Vectors, a test each, the gap at `D` 294 (finger travel in px):

| pull | 0 | 24 | 48 | 72 | 144 | 200 | 400 |
|---|---|---|---|---|---|---|---|
| gap | 0 | 12.63 | 24.22 | 34.90 | 62.39 | 80.05 | 125.84 |

A pull that goes back above its start pins at 0 and moves its reference along, as the tracker does
at a bound (`adw-swipe-tracker.c:427`). The first movement down pulls again at once, with no dead
travel.

## Indicator

| Decision | Value | Reason |
|---|---|---|
| While the finger pulls | `view-refresh-symbolic`, 16 px, centred in the 24 px box. Not a spinner | An `AdwSpinner` cannot be paused, and it means "work is running" in every Adwaita app, to the eye and to a screen reader (role `progress-bar`, always busy). Dimming it changes neither. A spinner under a finger that has not let go would announce work nobody has asked for. The icon is the one on the Refresh button of the same view, so it names what letting go will do, and it makes the swipe row's sentence a second time: an action's icon under the content, dim until armed |
| While refreshing | `AdwSpinner`, 24 × 24 px, in the same box | 24 px with 12 above and below fills the 48 px gap on the spacing steps. 16 px is the size of a spinner inside a row or a button and reads as belonging to the first message. 32 px leaves 8 px, which is no step. *Measured:* x 168 to 191 of 360, y 12 to 35 |
| Vertical place | fixed, 12 px below the view's top edge, uncovered by the content | Centred in a growing gap it would travel down with the list and jump back up at the release, and the eye would follow two things. Fixed, it is a thing the list was lying on, which is how the swipe row shows its icon. It is also why the gap can be clipped |
| Horizontal place | centred in the view, not in a content column | The gap belongs to the view. The widget cannot know about a clamp inside its child, and a clamped column is centred in the view anyway. *Measured:* centre at 180 of 360, 290 of 580, 375 of 750 |
| Icon to spinner | `GtkStack` crossfade, its 200 ms | Stock, and the same length as the armed step |
| At rest | the indicator is not child-visible | Nothing is drawn, the spinner's frame clock stops, and assistive technology sees no progress bar |

In the gap there is no disc, no shadow, no rotation with the pull and no colour. The icon and the
spinner are drawn in the foreground colour of whatever the view sits in. Only the floating
indicator has a surface, because it lies over rows.

### Armed

Two widgets carry the icon's opacity, so `--dim-opacity` never reaches C:

- The outer one (`.cue`) gets `gtk_widget_set_opacity (MIN (1, pull / 144))`. A pull fraction is a
  position, not a look.
- The inner one (the image) is styled by the stylesheet below: `--dim-opacity` until the view has
  the class `.armed`, then 1, over 200 ms `cubic-bezier(0.25, 0.46, 0.45, 0.94)`. That is the
  stylesheet's `$ease-out-quad`, the curve rows and buttons use, and not `ease-out`, which only the
  backdrop transition uses.

`.armed` is on exactly while a pull is claimed and `pull ≥ 144`. It comes off when the finger goes
back below 144 and when the finger lifts. At an armed release the icon's own fade and the stack's
crossfade to the spinner run over the same 200 ms, and both take the icon away.

**High contrast.** There `--dim-opacity` is 90 %, and a step from 90 to 100 cannot be seen. Under
`prefers-contrast: more` the icon uses `--disabled-opacity` until armed, which is 40 % in high
contrast, so the step is 40 to 100. The reason is the variable's meaning and not its number. A
release before the arm distance does nothing, so the action is unavailable, and Adwaita draws an
unavailable control at `--disabled-opacity`. High contrast lowers that value on purpose to pull
"can" and "cannot" apart. *Measured* in the `pulling` and `armed` references under `hc` and
`hc-dark`, with the renderer's provider bound to the settings. Unbound, the media query never
matches and the icon stays at 90 %. `PrielSwipeBin` has the same problem with its icon and takes
the same rule (P13).

### Floating indicator

An app-set `refreshing` never moves a row the person is reading. It opens the gap only while the
content is at its top. Otherwise the gap stays closed and the spinner floats over the content.

| Decision | Value | Reason |
|---|---|---|
| When | `refreshing` turns TRUE by the app and the content is scrolled. Never after a pull, which starts at the top | At row 300 nothing is being uncovered, and 48 px of shift under a reading eye or a resting finger is a defect. androidx and UIKit decide the same, see the reason for M9 |
| What "scrolled" means | the gesture's eligibility walk, started from the widget that `gtk_widget_pick` finds at the indicator's centre, 24 px below the middle of the view's top edge: at least one `GtkScrolledWindow` between it and the view has its vertical adjustment above its lower bound. If nothing is picked, the content is at its top | One test for "at the top" in the whole widget. The point is where the gap's spinner would sit, so the content that is asked is the content the gap would push away |
| When it is decided | once, when `refreshing` turns TRUE on a mapped view. On a view that is not mapped, when it is next mapped | A page lower in a navigation stack keeps its scroll position. Decided while hidden, it would come back with a gap above row 300, and closing that gap would shift the rows in sight |
| Surface | a round `.osd` surface of 36 × 36 px: the 24 px spinner, 6 px of padding, the pill radius | `.osd` is what libadwaita puts under a control that lies over content, and it brings both colours. `GtkVideo`'s overlay icon is the stock round one. A bare spinner over text cannot be read |
| Place | centred in the view, 6 px below its top edge | 6 + 6 puts the spinner 12 px from the top, exactly where the gap's spinner sits, so a refresh is always in one place. *Measured:* surface x 162 to 197 of 360, y 6 to 41. Spinner x 168 to 191, y 12 to 35 |
| Shadow, border, colour | none beyond `.osd` | The stylesheet gives an OSD surface no shadow, and this one gets none |
| Ring in high contrast | `box-shadow: 0 0 0 1px currentColor` under `prefers-contrast: more` | The ring of `button.osd`, the only high-contrast treatment an OSD surface has. *Measured* under `hc-dark`: one pixel at x 161 and 198, y 5 and 42. Under `hc` the ring is white on the white view, and the dark surface carries the contrast itself |
| Entry and exit | a `GtkRevealer` with a crossfade, at its 250 ms | Stock, and how `GtkVideo` brings its controls in over the picture. Nothing slides, so nothing reads as a row that moves |
| Input | `can-target` FALSE on the revealer | A touch or a click on the surface reaches the row beneath. *Measured:* `gtk_widget_pick` at its centre returns the widget under it |
| The content reaches its top while the indicator floats | nothing changes. It floats until `refreshing` turns FALSE | A change to the gap would shift the rows under a finger that is scrolling, which is what this form exists to avoid, and one refresh would show two indicators one after the other. A pull is not eligible meanwhile (M13) |
| The content is scrolled while the gap is open | nothing changes. The gap stays until `refreshing` turns FALSE | The same rule from the other side: one refresh keeps one form |

## States

Every row has a reference built from stock widgets in `tests/reftests/refresh-view/`. P21 renders
the widget into each state through its seam at 360 × 294 and compares, in light, dark, `hc`,
`hc-dark` and RTL. Nothing in the widget mirrors, so RTL equals LTR.

| State | Seam input | Shows |
|---|---|---|
| `rest` | no pull, `refreshing` FALSE | the child alone. No gap, no indicator |
| `uncovering` | pull 24 | gap 13 px at `D` 294. The icon's upper part shows, the list covers the rest. Outer opacity 24/144 |
| `uncovering-boxed` | pull 24, child a boxed-list page | the same on the window colour. The icon is cut at the gap, not at the first card |
| `pulling` | pull 48 | gap 24 px at `D` 294, outer opacity 48/144, not armed |
| `armed` | pull 200 | gap 80 px at `D` 294, the icon at full opacity, `.armed` on the view |
| `refreshing` | `refreshing` TRUE, settled | gap 48 px, the spinner |
| `refreshing-toolbar` | the same under a flat `AdwToolbarView` top bar, in a `.view` | header bar, gap and list in one colour, no line or shadow between bar and gap |
| `refreshing-boxed` | the same, child a boxed-list page | the gap in the window colour, 24 px of page margin below it |
| `refreshing-sidebar` | the same inside a split view's sidebar | the gap in the sidebar colour, the spinner centred in the sidebar |
| `refreshing-floating` | `refreshing` set TRUE with the list scrolled by 100 px, settled | no gap. The rows are where they were. The spinner lies on a round `.osd` surface over them, 6 px below the top edge |

Notes on the references:

- The gap is a `GtkOverlay` with `overflow: hidden` whose child is as tall as the gap. The
  indicator is its overlay child, 12 px from the top. That is the clip, built from stock parts.
- A reference cannot hold a moving spinner. It shows a `GtkImage` with an `AdwSpinnerPaintable`
  that has no widget, which draws one still frame. P21's seam offers the same swap for the
  `refreshing` states. Size and place of a real `AdwSpinner` in the node tree below were
  *measured* separately and are the same 24 × 24 px at the same place.
- The reference CSS of the pulling states holds one rule, the icon's opacity before it is armed,
  with its high-contrast variant. That of `refreshing-floating` holds the surface's padding, radius
  and ring. They are the stylesheet rules below under other selectors.
- The list in `refreshing-floating` takes no focus. GTK scrolls a focused row into view, and the
  reference has to stay at 100 px. P21's test file keeps that.
- P21's test files keep each reference's child subtree unchanged and replace only the box and the
  overlay by the widget.

### The gap has no colour of its own

The view draws no background. *Measured* in the four `refreshing` references and their dark and
high-contrast renders:

| Host | The gap shows |
|---|---|
| a `.view` (the demo's scenes, a message list) | the view colour, the same as the list's rows |
| a boxed-list page | the window colour, the same as the page margin |
| a sidebar | the sidebar colour |
| under a flat top bar | the bar's own colour continues. The bar's shadow belongs to the scrolled window and appears only while that is scrolled (`_toolbars.scss:342`), so at the top of the list no line separates bar, gap and list |

An app-set `refreshing` does not open the gap over a scrolled list (M17). Gap and scrolled list
meet only when the person scrolls during a refresh that began at the top. Then that shadow lies
below the gap and the gap reads as part of the bar, the way an `AdwBanner` would. This case is
read from the stylesheet and was not rendered.

### Sizes and text scale

Compact, medium and wide are `demo.md`'s: content 360, 580 and 750 px wide. Only the indicator's
centre moves. Arm distance, holding gap and both indicator sizes are pixels at every size.

At 200 % text nothing changes. *Measured:* the icon and the spinner still measure 16 px at 200 %,
while a label doubles. The widget has no text, and icons do not scale with it. Rows get taller
under the gap, as `demo.md` measured.

## CSS nodes and stylesheet

```
refresh-view[.armed]
├── stack.indicator
│   ├── widget.cue            AdwBin, opacity set from the pull
│   │   └── image             GtkImage, view-refresh-symbolic
│   └── image.spinner         AdwSpinner
├── <child>
└── revealer.floating         GtkRevealer
    └── widget.osd            AdwBin
        └── image.spinner     AdwSpinner
```

The stack is homogeneous, `halign` centre, `valign` start, transition type crossfade, duration at
its default. The revealer is `halign` centre, `valign` start, `can-target` FALSE, transition type
crossfade, duration at its default, and is drawn last, above the child.

```css
refresh-view > stack.indicator {
  margin-top: 12px;
  margin-bottom: 12px;
  min-width: 24px;
  min-height: 24px;
}

refresh-view > stack.indicator > .cue > image {
  opacity: var(--dim-opacity);
  transition: opacity 200ms cubic-bezier(0.25, 0.46, 0.45, 0.94);
}

@media (prefers-contrast: more) {
  refresh-view > stack.indicator > .cue > image { opacity: var(--disabled-opacity); }
}

refresh-view.armed > stack.indicator > .cue > image { opacity: 1; }

refresh-view > revealer.floating { margin-top: 6px; }

refresh-view > revealer.floating > .osd {
  padding: 6px;
  border-radius: 9999px;
}

refresh-view > revealer.floating > .osd > .spinner {
  min-width: 24px;
  min-height: 24px;
}

@media (prefers-contrast: more) {
  refresh-view > revealer.floating > .osd { box-shadow: 0 0 0 1px currentColor; }
}
```

These are all the rules. They live in `src/stylesheet/refresh-view.css`. The library has one
loader for the stylesheets of all its widgets: one provider per display at
`GTK_STYLE_PROVIDER_PRIORITY_THEME`, where libadwaita adds its own, so an app's and a user's CSS
still win. The loader binds the provider's `prefers-contrast`, `prefers-color-scheme` and
`prefers-reduced-motion` to the settings, or neither media query above ever matches (vocabulary,
"Pulling, uncovering, progress"). Whichever of P14 and P21 comes first builds the loader, and the
other adds its file.

## The gesture

| Decision | Value | Reason |
|---|---|---|
| Device | touchscreen only. A mouse drag moves nothing unless `allow-mouse-drag` is TRUE (default FALSE): the drag gesture is touch-only while it is FALSE and takes the primary mouse button too when TRUE, with the same claim, resistance and decision as a touch, and no haptic for a pointer. Keyboard and pointer otherwise use the app's action | Plan and concept. Mirrors `AdwSwipeTracker:allow-mouse-drag`, default FALSE (`adw-swipe-tracker.c:1243`). The property only turns the mouse on |
| Controller | a touch-only `GtkGestureDrag` in the capture phase on the view | 0002 |
| Eligible at drag-begin | `refreshing` is FALSE, no opening is still finishing (M8), the floating indicator is gone (M18 has ended), and every `GtkScrolledWindow` between the widget under the finger and the view has its vertical adjustment at its lower bound. Found with `gtk_widget_pick` and a walk up the parents, as `AdwSwipeTracker` looks for conflicts (`adw-swipe-tracker.c:595`) | The child may be a scrolled window, may wrap one, or may have none: an empty-state page is where people pull most. Nested lists must all be at their top |
| Claim | movement of at least `GtkSettings:gtk-dnd-drag-threshold`, read at drag-begin, never a literal. Vertical travel at least the horizontal, and downward. Anything else denies the sequence | 0002: the scrolled window claims when one axis exceeds that value, so the view has to decide at it. A sequence the view denies scrolls and overshoots as stock GTK |
| Eligible at the claim | `enabled` is TRUE, and `refreshing`, the opening and the floating indicator are asked again. `enabled` counts here and not at drag-begin, and setting it FALSE and TRUE again before the claim loses nothing | An app whose child answers from another process learns only during the touch whose drag it is (#28). It keeps `enabled` FALSE until the child says yes. No waiting beyond the threshold: a child such as WebKitGTK's view claims the sequence itself at `gtk_drag_check_threshold`, which denies the view's gesture, so a later yes would have nothing left to pull |
| Against a back swipe | the view decides at 8 px, `AdwNavigationView` at 16 px. A touch that starts downward and steeper than 45° at the top of a list is a pull and cannot turn into a back swipe. One that starts flatter is denied here and everything else works as before | Recorded as 0002 asks. The axes differ, so no rule is needed beyond the first movement's dominant axis, which is the tracker's own |
| Reversal past the start | the gap pins at 0, the sequence stays claimed, the list does not scroll in this touch | GTK has no public way to hand a claimed sequence to another gesture, and `AdwSwipeTracker` pins the same way at a bound. A finger that pulled and then pushed up has changed its mind, and the next touch scrolls. 0002 recorded this, and it stays |
| Overshoot glow | none during a claimed pull. Unchanged for every sequence the view does not claim, including every drag while `refreshing` is TRUE | 0002. The moving content is the feedback, and both together would say the same thing twice |
| Decision at release | distance only: `pull ≥ 144` refreshes, 143 does not. No flick rule in either direction | The icon is the promise, and what it shows at the release is what happens. A fast downward flick at the top of a list is the commonest way to arrive there, and a request to a server must not depend on a velocity |
| Haptics | `armed` once per gesture, at the first crossing of 144. `commit` at an armed release. Nothing on a cancel, nothing at the rubber band | As the swipe row. Going back and forth across 144 changes the icon each time and ticks once |

## Motion

The animated value is the gap in pixels. Every settle is an `AdwSpringAnimation` with the
navigation spring (damping 1, mass 1, stiffness 1000), **clamp TRUE**: an overshoot below 0 has
nothing to show, and one below 48 would cover the spinner. libadwaita clamps for the same reason.

A refresh shows in one of two forms, in the gap or floating. "At its top" and "scrolled" in the
table are the test under "Floating indicator". The floating indicator's only animated value is its
revealer's position, which GTK drives.

The initial velocity is the content's velocity at the release in px/s, downward positive. That is
the finger's velocity times the slope of `travel`, `0.55 × D² / (D + 0.55 × pull)²`
(`end-of-content.md`, "Motion"). The handoff is continuous at every pull distance.

*Measured*, `adw_spring_animation_get_estimated_duration`, clamped, velocity 0: 48 to 0 and 0 to
48 take 426 ms. The duration from the new armed gap (62 to 72 px) to 48 is to be taken again;
no device or timing run was made for P69 (see the P69 report).

"Reduced" is `gtk-interface-reduced-motion`, "off" is `gtk-enable-animations` FALSE.

| # | Trigger | Changes | From, to | Driver | Reduced | Off |
|---|---|---|---|---|---|---|
| M1 | the finger moves during a claimed pull | gap | to `travel (pull)` | the finger, every event | same | same |
| M2 | the same | `.cue` opacity | to `MIN (1, pull / 144)` | the finger | same | same |
| M3 | pull reaches 144 | `.armed` added, image opacity `--dim-opacity` to 1, `armed` haptic the first time | | CSS, 200 ms | same | jumps |
| M4 | pull falls below 144 | `.armed` removed, image opacity back | | CSS, 200 ms | same | jumps |
| M5 | release, pull below 144 | gap | current to 0 | spring, release velocity | same | jumps |
| M6 | release, pull at least 144 | `refreshing` becomes TRUE and notifies, then `refresh-requested`, `commit` haptic, the announcement. Gap current to 48. `.armed` removed, stack to the spinner | | spring, release velocity. Stack crossfade | same | jumps, stack switches |
| M7 | `refreshing` set FALSE, gap resting at 48 | gap | 48 to 0 | spring, velocity 0 | jumps | jumps |
| M8 | `refreshing` set FALSE while M6, M9, M10, M17 or M20 runs | nothing yet. M7 starts when that animation is done, or M18 if the indicator floats | | | as M7 or M18 | as M7 or M18 |
| M9 | `refreshing` set TRUE by the app, gap at 0, content at its top | the indicator appears with the spinner. Gap 0 to 48. The announcement | | spring, velocity 0 | jumps | jumps |
| M10 | `refreshing` set TRUE while M5 or M7 runs, content at its top | gap | current to 48 | spring, the running animation's velocity | jumps | jumps |
| M11 | the gap reaches 0 with `refreshing` FALSE | the indicator stops being child-visible, the stack goes back to the icon. It is child-visible again as soon as the gap is above 0 | | no transition, it is unmapped | same | same |
| M12 | a second touch during M5 or M7 that is eligible and claims | the animation stops where it is. The pull continues from the pull whose travel is the current gap. Stack to the icon | | the finger. Stack crossfade | same | same |
| M13 | a second touch during M6, M8, M9, M10, M17 to M20, the held gap or the floating indicator | not eligible. The list scrolls as stock, the gap and the floating indicator are untouched | | | same | same |
| M14 | a second touch that does not claim, at any time | nothing | | | same | same |
| M15 | the pull is cancelled: touch cancel, `enabled` set FALSE, the view unmapped | as M5 with velocity 0. No signal, no `commit` haptic | | spring | same | jumps |
| M16 | `refreshing` set TRUE by the app during a claimed pull | the pull ends, the rest of the touch is ignored. Then as M10 with velocity 0: a claimed pull has the content at its top. No signal | | spring | jumps | jumps |
| M17 | `refreshing` set TRUE by the app, gap at 0, content scrolled | the gap stays at 0 and no row moves. The floating indicator is revealed. The announcement | revealer position 0 to 1, drawn as opacity | `GtkRevealer` crossfade, 250 ms | there at once | there at once |
| M18 | `refreshing` set FALSE while the indicator floats, fully revealed | the floating indicator is hidden. At position 0 its spinner is not child-visible | 1 to 0 | `GtkRevealer` crossfade, 250 ms | gone at once | gone at once |
| M19 | `refreshing` set TRUE by the app while M5 or M7 runs, content scrolled | the announcement at once. The running animation goes on to 0 and ends as M11, then M17. If `refreshing` turns FALSE before that, nothing follows | | | as M17 | as M17 |
| M20 | `refreshing` set TRUE by the app while M18 runs | the revealer turns round where it is. The indicator floats again, wherever the content is scrolled to. The announcement | current to 1 | `GtkRevealer` crossfade, 250 ms | cannot happen, M18 takes no time | cannot happen |

Reasons, by row:

- **M5, M6 under reduced motion.** The spring is critically damped and clamped, so there is no
  overshoot to remove. A settle that continues a finger's movement stays, as `AdwNavigationView`
  keeps its motion whenever a gesture drives it.
- **M7, M9, M10, M16 under reduced motion.** No finger drives them. The precedent for a strip that
  opens above content by itself is `AdwBanner`, a `GtkRevealer`, and that does not animate under
  reduced motion. The crossfade and the 200 ms opacity step stay: a homogeneous `GtkStack` keeps
  its crossfade there, and libadwaita's stylesheet treats no opacity change as motion.
- **Animations off.** An `AdwAnimation` jumps to its end, the stack and CSS do not transition, and
  the spinner keeps turning because it shows progress. All stock behaviour, none of it written.
- **M6, order.** The property is TRUE before the signal runs. A handler that finishes at once and
  sets it FALSE gets M8: the gap opens fully and then closes. No minimum showing time is needed,
  because the opening already is one, and it adds no constant.
- **M9 and M17, the scroll position.** An app-set `refreshing` never shifts visible rows. Someone
  who presses Ctrl+R at row 300 has to see that something happens, so the spinner comes to them
  and the rows stay. androidx's `SwipeRefreshLayout` does the same: `setRefreshing (true)` without
  a gesture goes through `setRefreshingWithoutSwipeGesture` (`SwipeRefreshLayout.java:244`,
  `:525`), which shows the indicator at its resting position "near the top of the refreshing
  content" (documentation of `setProgressViewEndTarget`, `:358`) as an overlay, and the list
  keeps its scroll offset. Apple documents `UIRefreshControl.beginRefreshing()` for a refresh
  that an external event starts, and the call does not scroll the scroll view to the top. The
  draft opened the gap at any scroll position, as a banner opens. Pascal changed that at sign-off.
- **M9, M17 on a view that is not mapped.** The announcement and the busy state come at once. The
  form is chosen at the next map and nothing animates: the view first shows with the gap at 48 or
  with the indicator revealed.
- **M17, M18, M20.** A crossfade and no slide, because a spinner that travels in over rows reads
  as content that moves. `GtkRevealer` takes no time under reduced motion and with animations off
  (`gtkrevealer.c:293`), and a change of direction starts from the current position (`:305`). All
  stock behaviour, none of it written. M8 holds for M17 as for M9: the entry is the minimum
  showing time.
- **M19.** The gap is already closing and the rows are already moving up. Opening it again would
  shift them a second time, and a floating indicator over a gap that still shows its own would be
  two spinners. So one ends, then the other begins.
- **M20.** The indicator is still in sight. It stays what it is.
- **M12.** `AdwBottomSheet` pauses its animation when a swipe begins. Without it the list would
  slip away under a finger that is already on it.
- **M13.** While refreshing there is nothing a pull could ask for.

## API

`PrielRefreshView` is a final `GtkWidget` with the CSS name `refresh-view`. It is buildable, and
its `<child>` is the `child` property. No version macro is added before decision 0001.

| Member | Type | Default | Meaning |
|---|---|---|---|
| property **child** | `GtkWidget`, nullable | none | the content, usually a `GtkScrolledWindow` or something that holds one |
| property **refreshing** | `gboolean`, read and write, notifies only on change | FALSE | TRUE while the app loads. The view sets it TRUE itself at an armed release. Only the app sets it FALSE. Setting it TRUE shows the indicator without a gesture, in the gap when the content is at its top and floating over it otherwise, and emits no signal |
| property **allow-mouse-drag** | `gboolean` | FALSE | whether a drag with the primary mouse button pulls, as `AdwSwipeTracker:allow-mouse-drag`. FALSE leaves a mouse to the child. Applies from the next press. A touch pulls either way |
| property **enabled** | `gboolean` | TRUE | whether a pull is claimed. FALSE leaves every touch to the child. `refreshing` works either way. Read when the touch has reached the drag threshold, see "The gesture" |
| signal **refresh-requested** | no arguments, no return, `G_SIGNAL_RUN_LAST` | | a pull was released armed. `refreshing` is already TRUE. Emitted once per release and never for a change the app made |

```c
PRIEL_API GtkWidget *priel_refresh_view_new            (void);
PRIEL_API GtkWidget *priel_refresh_view_get_child      (PrielRefreshView *self);
PRIEL_API void       priel_refresh_view_set_child      (PrielRefreshView *self, GtkWidget *child);
PRIEL_API gboolean   priel_refresh_view_get_refreshing (PrielRefreshView *self);
PRIEL_API void       priel_refresh_view_set_refreshing (PrielRefreshView *self, gboolean refreshing);
PRIEL_API gboolean   priel_refresh_view_get_enabled    (PrielRefreshView *self);
PRIEL_API void       priel_refresh_view_set_enabled    (PrielRefreshView *self, gboolean enabled);
PRIEL_API gboolean   priel_refresh_view_get_allow_mouse_drag (PrielRefreshView *self);
PRIEL_API void       priel_refresh_view_set_allow_mouse_drag (PrielRefreshView *self, gboolean allow_mouse_drag);
```

The intended use is one function in the app that sets `refreshing` TRUE and starts loading. The
signal handler and the app's refresh action both call it, and its completion sets `refreshing`
FALSE. No `Ebb*` type, no threshold and no distance is public.

The seam (`src/priel-refresh-view-private.h`) can hold a pull at a given distance without a touch,
show the still spinner in either form, and report the gap, the form, the running animation and the
last announcement. How a
test file reaches it is P21's code, as in P14.

### Documentation paragraph

The class description, as it goes into the header:

> A view that refreshes its content when it is pulled down.
>
> Use `PrielRefreshView` only where the content comes from somewhere else, such as a mail server,
> a feed or a device, and where "check now" means something to the person. Content that keeps
> itself up to date does not need it, and a pull that visibly does nothing teaches people to
> distrust the gesture everywhere.
>
> The pull is a shortcut for touchscreens and never the only way to refresh. Give the app an
> action that does the same, bind it to <kbd>Ctrl</kbd>+<kbd>R</kbd> and <kbd>F5</kbd>, and show
> it as a button or a menu item. `PrielRefreshView` installs no shortcut and no action of its own.
>
> Set [property@Priel.RefreshView:refreshing] to `TRUE` when that action runs, so that the
> refresh shows whichever way it started, and to `FALSE` when the content has arrived
> or the attempt has failed. Tell the person what came of it: `PrielRefreshView` announces only
> the start.
>
> Only one `PrielRefreshView` should sit above any one list. Do not nest them.

## Accessibility

| Decision | Value | Reason |
|---|---|---|
| Role of the view | `GTK_ACCESSIBLE_ROLE_GROUP`, no name | libadwaita's role for a container that adds no meaning. A group without a name is passed over |
| Busy | `GTK_ACCESSIBLE_STATE_BUSY` TRUE on the **child** for as long as `refreshing` is TRUE, reset when it turns FALSE, moved when the child is replaced meanwhile | The list is what is being reloaded. The concept names the child |
| Icon | `GTK_ACCESSIBLE_ROLE_PRESENTATION` | It repeats what the finger is doing |
| Spinner | `AdwSpinner`'s own role and state, with the accessible label "Refreshing". Hidden from assistive technology whenever it is not the stack's visible page, and with the whole indicator at rest. The floating indicator's spinner carries the same label and is not child-visible unless revealed. Revealer and surface have no name | A progress bar without a name is noise |
| Announcement | "Refreshing" through `priel_announce ()` on the view, `GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM`, at every change of `refreshing` from FALSE to TRUE, whoever made it | Medium is polite in AT-SPI and what `AdwToastOverlay` uses. It does not interrupt, and low may never be spoken |
| Result | the app announces it | Only the app knows it. A toast is announced by its overlay already |
| Keyboard and pointer | nothing on the view. It takes no focus and has no tab stop | The path is the app's action, see the documentation paragraph |
| Reduced motion, animations off | the two columns of the motion table | |
| High contrast | the rule under "Armed" and the ring under "Floating indicator" | |
| RTL | nothing mirrors. The icon has no RTL variant, and none is wanted: it is the Refresh button's | |
| Large text | nothing changes, see "Sizes and text scale" | |

Strings, gettext domain `priel`:

| msgid | German | Translator comment |
|---|---|---|
| Refreshing | Wird aktualisiert | Read by screen readers when a view starts to refresh its content, and the name of its progress indicator |

P21's a11y tests assert the busy state on the child in both directions, the announcement's text
and priority through the seam for a pull and for an app-set `refreshing` at the top and scrolled,
the label of both spinners, and that neither indicator is presented at rest.

## Follow-ups for other phases

These are outside this file and are in the P20 report:

- **demo.md, scene 3 states.** Applied with the sign-off. `armed` read "the list held 96 px
  down". With the resistance above a list never rests 96 px down. The state is a pull of 96 px,
  and the list is 79 px down. `pulling` is a pull of 48 px and is 48 px down as written.
- **demo.md, scene 3 result.** Applied with the sign-off. The fourth refresh shows a toast, which
  is announced. The first three add a message and said nothing to a screen reader. The scene now
  announces "%d new message", plural "%d new messages", German "%d neue Nachricht", "%d neue
  Nachrichten", at medium priority on the list.
- **P13.** The swipe row's icon takes the high-contrast rule from "Armed", or both specs change
  together.
- **demo.md, scene 3 and the floating indicator.** The scene has no state for it. Ctrl+R on the
  scrolled list shows it, and P23 looks at it on the device.
- **P21, the stylesheet loader.** It binds its provider's media features, see "CSS nodes and
  stylesheet". `tests/render` binds them for a reference's CSS since this revision. Before, no
  `@media` rule of a reference matched.
- **P21.** The preset gains libadwaita's overshoot multiplier. `bench/traces/` needs a pull trace
  that releases at 71 px and one at 72 px of travel after the claim. The finger travels further
  than that by whatever it had moved when the claim happened.
- **0002.** The spike moved the list by the full drag offset, so its content jumped by the
  threshold at the claim. The widget swallows the threshold.

## Decisions for sign-off

Pascal approved these on 2026-11-25 by delegation, as recommended, with decision 8 changed. The
approval is provisional until the device review in P23.

1. Resistance: 1:1 up to 72 px, then libadwaita's overshoot, at most 10 px more. No new constant.
2. Arm distance 72 px at every size, without the row's 35 %. Holding gap 48 px.
3. While pulling the indicator is the refresh icon and not a spinner. The spinner appears at the
   release, by a 200 ms crossfade.
4. The spinner is 24 px, 12 px from the top of the view, fixed while the list uncovers it, centred
   in the view. In `armed` that leaves 43 px of empty gap below the icon. The alternative, centred
   in the growing gap, makes the indicator jump up at the release.
5. Before armed the icon sits at `--dim-opacity`, and under high contrast at `--disabled-opacity`
   (40 to 100 instead of 90 to 100). The swipe row takes the same rule. The alternative is
   `--disabled-opacity` at every contrast, one rule and no media query, against the concept's
   wording.
6. Release decides by distance only. A flick never refreshes and never cancels.
7. A pull that reverses past its start does not scroll the list in the same touch.
8. `refreshing` set by the app never shifts visible rows. At the top of the content it opens the
   gap. When the content is scrolled the gap stays closed, and the spinner floats over the content
   on a round `.osd` surface that fades in and out. A refresh keeps its form until it ends. Under
   reduced motion every change no finger drives jumps. Changed at sign-off: the draft opened the
   gap at any scroll position, as a banner would.
9. The view sets `refreshing` TRUE itself at an armed release and then emits `refresh-requested`.
10. The string "Refreshing", German "Wird aktualisiert", and the two demo follow-ups above.
11. The boolean property `allow-mouse-drag`, default FALSE, in the gesture table. Added 2026-11-26.

For the device review in P23, on decision 1: androidx's `SwipeRefreshLayout` moves what it pulls,
its indicator, at half the finger's travel (`DRAG_RATE = .5f`, `SwipeRefreshLayout.java:99`). This
view moves the content 1:1 up to 72 px. Decision 1 stays as written, and Pascal compares the two on
the device.

Signed off: 2026-11-25 (Pascal, by delegation: as recommended, decision 8 revised; provisional until the device review in P23)

Signed off: 2026-11-26 (Pascal, decision 11, `allow-mouse-drag`, default FALSE; relayed in chat)
