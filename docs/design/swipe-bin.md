# `PrielSwipeBin`, specified

The spec for swipe actions on rows. P14 builds the widget from it and chooses nothing: no distance,
no transition, no string. A gap here means stop and report.

Written 2026-11-26 by `paid-opus` with Fable (plan phase P13). Values come from
[adwaita-vocabulary.md](adwaita-vocabulary.md), the arbitration with the back swipe from
[decision 0001](../decisions/0001-back-swipe-vs-row-swipe.md), which since 2026-11-30 (P76)
reads rule 2. Numbers marked *measured* come from renders of the references below under
`dev/headless-run` at 360 × 320 on 2026-11-25 and 2026-11-26, and from `AdwSpringAnimation` asked
for its values on the same days. No widget exists yet, so nothing here was measured on one.

## The widget in one paragraph

The bin wraps a row's content and gives the row up to two actions, one per side. A finger that
moves sideways slides the content 1:1. In the strip the content has left lies the action's colour
with its icon, fixed at the row's edge. Past the arm distance the icon goes to full strength, and
a release there commits. Then the content either springs back, or it leaves and the row closes,
and the action runs when that movement has ended. A release before the arm distance springs back
and nothing happens. There is no resting open state and there are no buttons to tap. Every action
a swipe can trigger is also in the row's menu, and the bin hands the app the menu model for it.

## Geometry

| Decision | Value | Reason |
|---|---|---|
| What moves | the content node, allocated with a horizontal translation of `offset`. The bin's own size and place never change while the content slides | Only a transform leaves the child's layout alone, so labels do not re-ellipsize while a finger moves them |
| Offset | whole pixels, from 0 to the bin's width, on the side that opened | `AdwBottomSheet` rounds every position (`adw-bottom-sheet.c:630`). The content follows 1:1, there is no resistance and no rubber band: at the far end it is gone and nothing lies beyond |
| Sides | the start action lies at the start edge and shows when the content moves towards the end. The end action is its mirror | The icon appears where the finger came from, and the same movement that reveals it carries the content away |
| One side per gesture | the side is fixed at the claim. A finger that comes back past where the content rests holds the offset at 0, and the other side stays shut for the rest of the touch | Decision 0001: a reversal cancels and never commits the opposite action. The content is still where the finger is whenever the finger is on the open side |
| Arm distance | `ebb_is_armed (offset, width, preset)`, which is max(72 px, 35 % of the bin's width) of visible offset: 126 px at 360, 203 px at 580, 263 px at 750 | Concept §8.1 and the preset, unchanged. 72 px is the pull-to-refresh distance, so the thumb learns one number for narrow rows |
| Request | the content's, with the content node's padding. During the collapse the height is scaled, see M8 | A row with a bin measures like the same row without one. *Measured:* message rows stay 75 px, tide rows 54 px |
| Clip | `gtk_widget_set_overflow (bin, GTK_OVERFLOW_HIDDEN)`, set once at construction | Sliding content must not draw over the neighbouring rows or the list's edge, and the clip is what rounds the strip, see "Corners" |

## Hosting a bin in a row

`list > row` has 2 px of padding, so a bin inside a stock row leaves a rim the strip cannot reach.
libadwaita solves the same problem for sidebar rows with a context menu: `.navigation-sidebar >
row { padding: 0 }`, and the padding returns on the row's child (`_sidebars.scss`, with the
comment that the edges would otherwise be unclickable). The bin follows that pattern with a style
class on the list.

| Host | Classes on the list | What the stylesheet does |
|---|---|---|
| plain `GtkListBox` | `flush-rows` | row padding 0, content node padding 2 px |
| boxed list | `boxed-list flush-rows`, or `boxed-list-separate flush-rows` | the same. Separator, radius and focus ring stay on the row |
| rich list | `rich-list flush-rows` | row padding 0 and min-height 0. The content node gets `.rich-list`'s `8px 12px` and `min-height: 32px`, the child box its `border-spacing: 12px` |
| navigation sidebar | `navigation-sidebar flush-rows` | row padding 0. The row keeps its 6 px side margin, 9 px radius, 36 px min-height and its hover and selection background. The content node gets the row's `0 8px` (`_sidebars.scss:192`, libadwaita 1.10.0), the strip's icon sits 8 px from the edge. The bin inherits the radius and clips, so the strip has the row's rounded corners and reaches its edge |
| `GtkListView` item | the same classes on the list view | the same rules under `listview`. The bin is the list item's child |

The bin is the row's direct child, or the child of the row's menu holder, see "With a context
menu". A swipe row in a `GtkListBox` is a `GtkListBoxRow` whose child is the bin. `AdwActionRow` is itself the row and cannot be wrapped, so its look comes from the
child: a box with 12 px side margins and 50 px minimum height, as the boxed references build it.

`flush-rows` is one class for every list whose rows hand their padding to a child. It names what
the list does and not the widget inside, so the context menu holder from P17 can use it too.

### With a context menu

The menu belongs to the whole row and the swipe to its content. So the holder is the row's child
and the bin is the holder's child: row, holder, bin, content. A right click on the row's padding
then still opens the menu, which is the reason libadwaita gives for its sidebar rows, and the
popover points at a widget that does not slide. The holder takes `border-radius: inherit` so the
bin still inherits the row's radius, and the `flush-rows` rules get a second form with the holder
between row and bin. P17 writes both into `context-bin.md` for the holder it chooses.

One touch never does both. A long press gives up once the finger has moved past the drag
threshold, 8 px (`gtkgesturelongpress.c:167`), and the tracker claims at 16 px.

The app gives the holder the bin's `menu-model`, alone or as a section of a larger menu.

### Corners

A boxed list rounds the row: the top corners of the first, the bottom corners of the last, all
four in `.boxed-list-separate`. The bin takes that radius with `border-radius: inherit`, and its
`overflow: hidden` clips the strip to it (GTK clips children to the rounded padding box,
`gtkwidget.c:12217`). Both are public. No rule names a corner, so first, middle, last and only
row need no cases.

*Measured* in `boxed-exiting-end`, light: the four outer corner pixels of the list, `(13,25)`,
`(346,25)`, `(13,186)` and `(346,186)`, show window colour and shadow, the strip's centre is
`(224,27,36)`, and the separator at `(180,78)` is intact at `(237,237,238)`. Without the
`inherit` rule all four corners are `(224,27,36)`. `boxed-only-exiting-end` and
`separate-exiting-end` keep clean corners the same way. The focus ring is the row's own outline.
The bin clips its children, never its parent, so the ring is untouched.

## The action strip

| Decision | Value | Reason |
|---|---|---|
| Where the colour lies | only in the strip the content has left: an action node as wide as the offset, at the edge of its side. Nothing lies under the content | `--card-bg-color` is translucent in dark, so a layer under the content would tint every boxed row at rest. *Measured* in dark: the card is `(52,52,55)` at rest and beside a strip alike |
| When the node exists | from the claim until the bin is at rest again. At rest the bin has one child node | A row at rest costs what a row without a bin costs |
| Roles | `PRIEL_SWIPE_ROLE_ACCENT` (default), `_DESTRUCTIVE`, `_SUCCESS`, `_WARNING`. The node carries `.destructive`, `.success` or `.warning`, and no class for accent | The concept's four. Each rule sets `--<role>-bg-color` under `--<role>-fg-color`. `error` is left out: it draws like destructive and names a state, where a swipe names an action |
| Icon | the action's `icon-name`, 16 px symbolic, in the role's foreground colour, centred vertically | The stylesheet's icon size. GTK picks an icon's `-rtl` variant by itself (`gtkicontheme.c:2196`) |
| Icon place | fixed, 14 px from the row's edge on its side. In a rich list 12 px, in a navigation sidebar 8 px | 14 px is where an `AdwActionRow` prefix starts (2 px row padding and 12 px header margin). In a rich list the avatar starts at 12 px, in a sidebar the row's content at 8 px, and the row's neighbours win. The concept's 18 px came from the TypeScript widget and has no source in Adwaita |
| Fixed or travelling | fixed. The content uncovers it | It is the same idea as pull to refresh: the indicator lies still and only content moves. A travelling icon would be a second moving thing, and it would move away from the edge the thumb is at |
| Strip narrower than 14 + 16 px | the strip clips the icon. At offset 20 the half next to the edge shows | Nothing pops in. The icon is uncovered like everything else under the content |
| Text in the strip | none | The strip is 16 px of icon at the arm distance of a narrow row. The title lives in the menu |

### Armed

Before the arm distance the icon is at `--dim-opacity`. Armed, the bin carries `.armed` and the
icon goes to full opacity over 200 ms with `cubic-bezier(0.25, 0.46, 0.45, 0.94)`. That is the
curve of rows, buttons and focus rings, 155 uses in the stylesheet. The concept's "ease-out" is
the backdrop transition and has 18 uses, all for unfocused windows. The value never enters C: the
widget toggles the class.

Under high contrast `--dim-opacity` is 90 %, and a step from 90 to 100 does not read. There the
icon waits at `--disabled-opacity`, 40 %, so the step is 40 to 100. This is the rule of
[refresh-view.md](refresh-view.md), "Armed", word for word, and both specs change together or not
at all. `--disabled-opacity` is Adwaita's cue for "not available yet", which is what an unarmed
action is.

The colour of the strip does not change when armed. A strip that turned red only past the
threshold would hide what the swipe is about to do until it is nearly done.

## States

Every row has a reference built from stock widgets in `tests/reftests/swipe-bin/`. P14 renders
the widget into each state through its seam at 360 × 320 and compares, in light, dark, `hc`,
`hc-dark` and RTL. In RTL start and end swap sides and nothing else changes. The rich-list states
move the second message row, the boxed states move every row.

| State | Seam input | Shows |
|---|---|---|
| `rest` | offset 0 | the child alone. No action node |
| `peek-start` | start side, offset 20 | a 20 px accent strip at the start edge. The icon's first 8 px show, the content covers the rest |
| `below-start` | start side, offset 48 | the whole icon at `--dim-opacity`, 12 px from the edge, not armed |
| `armed-start` | start side, offset 180 | half the width. `.armed`, the icon at full opacity |
| `exiting-start` | start side, offset 360 | the content has left. The strip fills the row |
| `peek-end` | end side, offset 20 | the mirror of `peek-start` in the destructive colour, strip at x 340 to 359 |
| `below-end` | end side, offset 48 | the mirror of `below-start`, icon at x 332 to 347 |
| `armed-end` | end side, offset 180 | the mirror of `armed-start` |
| `exiting-end` | end side, offset 360 | the mirror of `exiting-start` |
| `collapsing` | end side, exited, collapse at 0.6 | the row is 30 px high, 0.4 of its 75 px. The strip fills it, the icon stays centred |
| `boxed-rest` | boxed list of three, offset 0 | a stock boxed list. Nothing tells that the rows hold bins |
| `boxed-below-start` | boxed list, every row start side, offset 48 | first, middle and last corner on the start side, icon 14 px from the edge |
| `boxed-below-end` | boxed list, every row end side, offset 48 | the same on the end side |
| `boxed-exiting-end` | boxed list, every row end side, offset 336 | all four outer corners rounded, both separators visible |
| `boxed-only-exiting-end` | boxed list of one, end side, offset 336 | one row with four rounded corners |
| `separate-exiting-end` | `.boxed-list-separate`, every row end side, offset 336 | every row rounded on all corners |
| `plain-below-end` | plain list, every row end side, offset 48 | the strip reaches the row's edge, no rim |
| `roles` | boxed list of four, start side, offset 48, one role each | accent, destructive, success and warning, each with its foreground on the icon |

Notes on the references:

- The bin is a `GtkOverlay` with `overflow: hidden` and the class `bin`. The content box is its
  child and carries `content`, so in a reference the content node and the child are one widget.
  The strip is an overlay child with the class `action`, as wide as the offset.
- A reference cannot transform a widget. It shifts the content with a negative margin on one side
  and the same positive margin on the other, per direction of text. The pixels are the same.
- The reference CSS holds the stylesheet below under those class names, the `list` half of each
  selector only, and the margins of its state.
- P14's test files keep each reference's child subtree and replace the overlays by the widget.

## CSS nodes and stylesheet

```
swipe-bin[.armed]
├── widget.action[.destructive|.success|.warning]   only while the bin is not at rest
│   └── image                                       GtkImage, the action's icon-name
└── widget.content
    └── <child>
```

The action node is a private widget with `overflow: hidden` and no minimum width. The bin
allocates it the vacated strip. It places its image at the image's natural size against the row's
edge, so the image is never allocated less than it asks for, and the node's clip cuts what does
not fit. The content node is a private widget too: it holds the padding, and it is what the bin
translates.

```css
list.flush-rows > row,
listview.flush-rows > row { padding: 0; }

list.flush-rows > row > swipe-bin,
listview.flush-rows > row > swipe-bin { border-radius: inherit; }

list.flush-rows > row > swipe-bin > .content,
listview.flush-rows > row > swipe-bin > .content { padding: 2px; }

list.flush-rows.rich-list > row,
listview.flush-rows.rich-list > row { min-height: 0; }

list.flush-rows.rich-list > row > swipe-bin > .content,
listview.flush-rows.rich-list > row > swipe-bin > .content {
  padding: 8px 12px;
  min-height: 32px;
}

list.flush-rows.rich-list > row > swipe-bin > .content > box,
listview.flush-rows.rich-list > row > swipe-bin > .content > box { border-spacing: 12px; }

/* A navigation sidebar's row pads 0 8px (_sidebars.scss:192). The row keeps its margin, radius,
 * min-height and selection; the padding moves to the content node. */
list.navigation-sidebar.flush-rows > row > swipe-bin > .content,
listview.navigation-sidebar.flush-rows > row > swipe-bin > .content { padding: 0 8px; }

list.navigation-sidebar.flush-rows > row > swipe-bin > .action > image,
listview.navigation-sidebar.flush-rows > row > swipe-bin > .action > image { margin: 0 8px; }

swipe-bin > .action {
  background-color: var(--accent-bg-color);
  color: var(--accent-fg-color);
}

swipe-bin > .action.destructive {
  background-color: var(--destructive-bg-color);
  color: var(--destructive-fg-color);
}

swipe-bin > .action.success {
  background-color: var(--success-bg-color);
  color: var(--success-fg-color);
}

swipe-bin > .action.warning {
  background-color: var(--warning-bg-color);
  color: var(--warning-fg-color);
}

swipe-bin > .action > image {
  margin: 0 14px;
  opacity: var(--dim-opacity);
  transition: opacity 200ms cubic-bezier(0.25, 0.46, 0.45, 0.94);
}

list.flush-rows.rich-list > row > swipe-bin > .action > image,
listview.flush-rows.rich-list > row > swipe-bin > .action > image { margin: 0 12px; }

@media (prefers-contrast: more) {
  swipe-bin > .action > image { opacity: var(--disabled-opacity); }
}

swipe-bin.armed > .action > image { opacity: 1; }
```

These are all the rules. They live in `src/stylesheet/swipe-bin.css`. The library has one loader
for the stylesheets of all its widgets: one provider per display at
`GTK_STYLE_PROVIDER_PRIORITY_THEME`, where libadwaita adds its own, so an app's and a user's CSS
still win. The loader binds the provider's `prefers-contrast`, `prefers-color-scheme` and
`prefers-reduced-motion` to the settings, or the media query above never matches. Whichever of
P14 and P21 comes first builds the loader, and the other adds its file. The wording is the same
in [refresh-view.md](refresh-view.md).

Every selector that takes padding from a row is more specific than libadwaita's (`list > row`,
`.rich-list > row`), so the order of the providers does not matter. The role rules set both
colours themselves. libadwaita's `.success` and `.warning` remap `--accent-*` for their subtree
and the stylesheet has no `.destructive` of that kind, so a rule per role is the one form that
covers all four.

## The gesture

| Decision | Value | Reason |
|---|---|---|
| Devices | touchscreen and touchpad. By default a mouse drag moves nothing: `ebb_swipe_tracker_set_mouse_enabled (tracker, allow_mouse_drag)` with `allow-mouse-drag` FALSE. TRUE lets the primary button drag, with the claim, the offset and the decision of a touch. Nothing else changes: no haptic for a pointer, and the menu stays the pointer's path | Mirrors `AdwSwipeTracker:allow-mouse-drag`, default FALSE (`adw-swipe-tracker.c:1243`). A mouse drag on a row selects text or drags the row, so the property only turns it on |
| Tracker | one `EbbSwipeTracker` on the bin, horizontal, with `priel_adwaita_preset ()` exactly as it is, extent the bin's width, reversed when the bin's direction is RTL | Decision 0001. `AdwNavigationView` reverses its own tracker the same way, so a swipe towards the end means the same thing to both |
| When the directions are set | when a finger lands and when a touchpad scroll begins: at `drag-begin` of a touch-only probe gesture and at `scroll-begin` of a probe scroll controller. The bin adds both before it creates the tracker | The prototype's `probe_begin_cb`. The answer has to be there before the tracker can claim, and it can differ from one touch to the next |
| A side opens when | its action is set, the action's `enabled` is TRUE and its `action-name` is set. Otherwise the direction is disabled for the tracker, nothing moves, and the sequence is denied | A side without an action is never claimed, so a back swipe or a carousel above the list still gets the touch |
| A swipe is never a tap | if the finger went 16 px, at least as much sideways as up or down, and lifts without anybody having claimed, the bin claims at that moment. That cancels the click of the row and of a button in it, also when the finger came back | A row with an action on one side only opened when it was swiped the other way (#49), and a button in it was pressed. GTK's click does not look at how far the finger went. Claiming earlier would take the touch from a pager or a back swipe. The gesture sits on the content node: a claim cancels the gestures of other widgets only, and the tracker, on the bin, would miss the end of the touch and stay stuck |
| Against the back swipe | rule 2 of decision 0001 (P76): the row claims inside its bounds, and the navigation view keeps a strip of `edge_strip_px` (32 px) along the leading edge of itself, mirrored in RTL. If an ancestor `AdwNavigationPage` has `can-pop`, `adw_navigation_view_get_previous_page` returns a page for it and the touch starts in the strip, the start side does not open for this touch. A scroll has no position and never starts in the strip | The strip is measured against the `AdwNavigationView`, where its swipe begins (`in_back_strip`, `src/priel-swipe-bin.c`). On a root page both sides work everywhere, except that a collapsed `AdwOverlaySplitView` with `enable-show-gesture` TRUE and a closed sidebar has a second strip, its swipe area (`adw_swipeable_get_swipe_area` with `is_drag` TRUE, 32 px, mirrored for RTL): a touch that starts in it does not open the side that points at the sidebar (`in_show_strip`, `docs/design/sidebar-gesture.md`). The check is public API on both ends |
| Claim | the tracker's own. Touch: 16 px of travel, at least as much sideways as up or down, in an enabled direction. Touchpad: the first scroll event that is at least 1.2 times as horizontal as vertical | `AdwSwipeTracker`'s numbers, from the preset. A sequence the tracker rejects scrolls the list as stock |
| Claim travel | swallowed. The offset counts from where the finger was at the claim: the first `update` after `begin` sets the origin. A touchpad has nothing to swallow, its offset starts at 0 | `AdwSwipeTracker` does it (`adw-swipe-tracker.c:743`). Ebb counts from touch-down, so without this the content would jump 16 px at the claim |
| Side | the direction of the claim decides it, and it stays until the bin is at rest | See "One side per gesture" |
| Offset | `CLAMP (travel since the origin towards the open side, 0, width)`, rounded to whole pixels | The prototype's `r->offset = MAX (offset, 0)` |
| Reversal | never opens the other side. The bin never calls `ebb_settle_direction`, so the preset's `flick_reverses` stays TRUE for the widgets that page, and the bin does not read it | Decision 0001 without touching Ebb's Adwaita preset. A carousel wants a flick to turn the page back. A row wants it to cancel |
| Decision at release | `ebb_decide (offset, velocity towards the open side, width, device, preset)`. At 300 px/s or more (touchpad 600 units/s) a flick towards the open side commits and a flick back cancels, at any offset above 0. Slower than that, armed commits and anything else cancels | Concept §8.1: armed, or earlier on a flick in the same direction. The vectors are Reminder's and are tested in `behaviour/` |
| Touchpad release | the tracker's `end` at `scroll-end`, decided the same way | One decision for both devices |
| Haptics | `armed` once per gesture, at the first crossing of the arm distance. `commit` at a committing release. Nothing on a cancel. At P06's default strengths | The prototype: the flag resets at `begin`, so going back and forth across the threshold changes the icon each time and ticks once |

## Motion

The animated value of every settle is the progress, `offset / width`, from 0 to 1, as
`AdwNavigationView` animates its transition (`adw-navigation-view.c:2151`). Every settle is an
`AdwSpringAnimation` with the navigation spring (damping 1, mass 1, stiffness 1000), epsilon at
its default, **clamp TRUE**: past rest an overshoot would open the other side, and past the far
end there is nothing to show. libadwaita clamps for the same reason. The initial velocity is the
release velocity towards the open side, divided by the width for a touch and by the preset's
touchpad base distance for a touchpad.

Progress and not pixels, because the action waits for the animation's `done`. *Measured*,
`adw_spring_animation_get_estimated_duration`, clamped, width 360: in progress a cancel takes 189
ms from 20 px, 221 ms from 48 px, 255 ms from 126 px, 268 ms from 180 px and 292 ms from 359 px.
An exit takes 268 ms from 180 px and 286 ms from 48 px at 300 px/s. The same springs in pixels
report 426 to 494 ms, although the rounded value is at its target after 209 to 281 ms. An action
that waited for those would come 200 ms after the row had stopped.

A commit that springs back keeps the release velocity, so the content first runs on a little.
*Measured:* from 48 px at 1000 px/s it reaches 54 px and is at rest after 237 ms, from 180 px at
3000 px/s it reaches 195 px and takes 282 ms.

"Reduced" is `gtk-interface-reduced-motion`, which the bin reads from `GtkSettings` itself. "Off"
is `gtk-enable-animations` FALSE.

| # | Trigger | Changes | From, to | Driver | Reduced | Off |
|---|---|---|---|---|---|---|
| M1 | the finger moves during a claimed swipe | offset | to the clamped travel, see "The gesture" | the finger, every event | same | same |
| M2 | the offset reaches the arm distance | `.armed` added, icon opacity `--dim-opacity` to 1, `armed` haptic the first time in this gesture | | CSS, 200 ms | same | jumps |
| M3 | the offset falls below the arm distance while the finger is down | `.armed` removed, icon opacity back | | CSS, 200 ms | same | jumps |
| M4 | release, decided cancel | `.armed` removed. Progress to 0. At the end the bin is at rest and the action node is gone | current to 0 | spring, release velocity | same | jumps |
| M5 | release, decided commit, `dismisses` FALSE | `commit` haptic. `.armed` added if the release came before the arm distance, without the `armed` haptic. Progress to 0 | current to 0 | spring, release velocity | same | jumps |
| M6 | M5 has ended | the bin is at rest. Then it activates the action and announces it | | none | same | same |
| M7 | release, decided commit, `dismisses` TRUE | `commit` haptic, `.armed` as in M5. Progress to 1: the content leaves and the strip fills the row | current to 1 | spring, release velocity | same | jumps |
| M8 | M7 has ended | the bin's height is `round (natural × (1 − collapse))`, minimum and natural alike. The strip fills what is left, the icon stays centred and is clipped at the end | collapse 0 to 1 | `AdwTimedAnimation`, 200 ms, `ADW_EASE` | jumps | jumps |
| M9 | M8 has ended | the bin goes back to rest: offset 0, full height, no action node. Then it activates the action and announces it. Both happen before the next frame | | none | same | same |
| M10 | a second touch or scroll claims while M4 runs | the spring stops where it is. The swipe continues from the current offset on the same side, towards either direction | | the finger | same | cannot happen, M4 takes no time |
| M11 | a second touch or scroll while M5, M7 or M8 runs | not claimed. The movement goes on, and the touch scrolls the list or does nothing, as stock | | | same | cannot happen |
| M12 | the swipe is cancelled: touch cancel, the open side's action unset, disabled or replaced, the child replaced, the bin's direction of text changed | as M4 with velocity 0. No haptic, no action, no announcement | current to 0 | spring | same | jumps |
| M13 | the bin is unmapped | a claimed swipe and M4 end at rest at once. M5, M7 and M8 jump to their end, and M6 or M9 follow at once: the action is activated | | none | same | same |
| M14 | a touch or scroll towards a side that does not open | nothing. The sequence is denied and goes to whoever wants it | | | same | same |
| M15 | the action is activated without a gesture: from the menu, a shortcut, `swipe.start` or `swipe.end` | nothing in the bin. If the app removes the row, it goes as any row goes | | | same | same |
| M16 | a removed item comes back, by Undo | a new row at rest. It appears as stock | | | same | same |

Reasons, by row:

- **M4, M5, M7 under reduced motion.** The spring is critically damped and clamped, so there is no
  overshoot to remove. A settle that continues a finger's movement stays, as `AdwNavigationView`
  keeps its motion whenever a gesture drives it.
- **M8 under reduced motion.** No finger drives the collapse. `GtkRevealer` closes without
  animation under reduced motion (`gtkrevealer.c:296`), and the collapse does the same. The 200
  ms opacity step stays, because libadwaita's stylesheet treats no opacity change as motion.
- **Animations off.** An `AdwAnimation` jumps to its end and CSS does not transition. A
  committing release then activates the action in the same event. Stock behaviour, none of it
  written.
- **M5, M7, a flick before the arm distance.** The icon goes to full strength at the release and
  rises while the content settles. What the strip shows at the end is what happened. The `commit`
  haptic already says it, so `armed` does not tick as well.
- **M6, the action after the spring.** The demo's start action swaps its icon between read and
  unread. Activated at the release, the strip would show the opposite icon while it closes, and a
  list that filters by the changed state would destroy the row in mid-movement. A quarter of a
  second later neither can be seen.
- **M8, the driver.** The nearest thing in libadwaita to a row that closes is a tab that closes:
  200 ms `ADW_EASE` (`adw-tab-box.c:31`). The height follows `collapse` linearly, and the easing
  is the animation's. The row needs no minimum height for this: `flush-rows` takes it off the row
  and puts it on the content node.
- **M9, the action after the collapse.** A list model destroys the row the moment its item is
  removed, so an action at the release would end every animation before it began. After the
  collapse the row is 0 px high when it goes, and its neighbours do not move again. The app shows
  its Undo toast in the handler, about half a second after the release.
- **M9, rest before the action.** A `GtkListView` recycles the row for another item inside the
  handler, and that item must find a bin at rest. No frame lies between the two steps. An app that
  keeps the item gets its row back at full height at once, which tells its author to remove it.
- **M6 and M9, the item that was swiped.** The bin takes the action's title, name and target at the
  release. A list that jumps far while the row settles, from an index strip for one, hands the row
  to another item and the factory sets that item's target; the commit still runs with the first
  one. An action without a target that asks the row for its item is outside the bin's reach, so a
  row in a list view sets the target.
- **M9 in a boxed list.** The row keeps what belongs to the row: the 1 px separator, and in
  `.boxed-list-separate` the 12 px margin. They go when the item goes, without animation. The bin
  cannot reach them, and a rule that could would have to know the app's model.
- **M10.** `AdwBottomSheet` pauses its animation when a swipe begins (`adw-bottom-sheet.c:1067`),
  at the claim and not at the touch. A touch that turns out to be a scroll therefore never stops
  a row half way. While M4 runs the bin enables both directions, so a finger can catch the row
  and push it home.
- **M11.** The `commit` haptic is a promise. A second touch that could take the action back would
  break it, and the prototype's interrupt, which did, is not carried over.
- **M13.** `AdwAnimation` skips to its end when its widget is unmapped (`adw-animation.c:229`). A
  committed action is never lost because its row scrolled out of sight or its page was popped.
- **M15.** The app's action does not pass through the bin, and the bin cannot tell which row an
  action will remove. A row that leaves without a gesture leaves as it does in every GNOME app.
- **M16.** The bin holds no state about items. The toast is where the eye is at that moment.

## API

`PrielSwipeBin` is a final `GtkWidget` with the CSS name `swipe-bin`. It is buildable, and its
`<child>` is the `child` property. `PrielSwipeAction` is a final `GObject` that describes one
action. It is not a widget. The properties follow decision 0001, "API consequence": two action
properties and none for the arbitration. No version macro is added.

| Member | Type | Default | Meaning |
|---|---|---|---|
| bin property **child** | `GtkWidget`, nullable | none | the row's content |
| bin property **start-action** | `PrielSwipeAction`, nullable | none | the action at the start edge. Moving the content towards the end reveals it |
| bin property **end-action** | `PrielSwipeAction`, nullable | none | the action at the end edge |
| bin property **allow-mouse-drag** | `gboolean` | FALSE | whether a drag with the primary mouse button moves the content, as `AdwSwipeTracker:allow-mouse-drag`. FALSE leaves a mouse to the child. Touchscreen and touchpad work either way. Changing it applies from the next press |
| bin property **menu-model** | `GMenuModel`, read-only, never NULL | empty | one item for each action that has a title and an action name, start first, with the action's title, action name and target. It changes in place when an action changes |
| bin action **swipe.start** | widget action, no parameter | | activates the start action without any motion, see M15. Enabled while the start side would open, apart from the back-swipe rule |
| bin action **swipe.end** | widget action, no parameter | | the same for the end action |
| action property **title** | string, nullable | none | the label of the menu item and the text of the announcement. An underscore marks the mnemonic, as in every menu label |
| action property **icon-name** | string, nullable | none | the symbolic icon in the strip. Without one the strip is colour only |
| action property **action-name** | string, nullable | none | the `GAction` to activate, looked up from the bin, so `app.`, `win.` and any group on the row are found |
| action property **action-target** | `GVariant`, nullable | none | the parameter the action is activated with |
| action property **role** | `PrielSwipeRole` | `PRIEL_SWIPE_ROLE_ACCENT` | the colour of the strip |
| action property **dismisses** | `gboolean` | FALSE | TRUE when the action removes the item. A commit then sends the content out and closes the row, M7 to M9. FALSE springs back, M5 and M6 |
| action property **requires-distance** | `gboolean` | FALSE | TRUE when speed alone must not commit: the swipe commits only if it is armed at the release, however fast it is. A flick back still cancels. For an action that reaches somebody else at once and has no Undo, such as a call (#27) |
| action property **enabled** | `gboolean` | TRUE | FALSE shuts the side. Nothing moves and the touch is not claimed |

```c
typedef enum {
  PRIEL_SWIPE_ROLE_ACCENT,
  PRIEL_SWIPE_ROLE_DESTRUCTIVE,
  PRIEL_SWIPE_ROLE_SUCCESS,
  PRIEL_SWIPE_ROLE_WARNING,
} PrielSwipeRole;

PRIEL_API GtkWidget        *priel_swipe_bin_new              (void);
PRIEL_API GtkWidget        *priel_swipe_bin_get_child        (PrielSwipeBin *self);
PRIEL_API void              priel_swipe_bin_set_child        (PrielSwipeBin *self, GtkWidget *child);
PRIEL_API PrielSwipeAction *priel_swipe_bin_get_start_action (PrielSwipeBin *self);
PRIEL_API void              priel_swipe_bin_set_start_action (PrielSwipeBin *self, PrielSwipeAction *action);
PRIEL_API PrielSwipeAction *priel_swipe_bin_get_end_action   (PrielSwipeBin *self);
PRIEL_API void              priel_swipe_bin_set_end_action   (PrielSwipeBin *self, PrielSwipeAction *action);
PRIEL_API GMenuModel       *priel_swipe_bin_get_menu_model   (PrielSwipeBin *self);

PRIEL_API PrielSwipeAction *priel_swipe_action_new                      (void);
PRIEL_API const char       *priel_swipe_action_get_title                (PrielSwipeAction *self);
PRIEL_API void              priel_swipe_action_set_title                (PrielSwipeAction *self, const char *title);
PRIEL_API const char       *priel_swipe_action_get_icon_name            (PrielSwipeAction *self);
PRIEL_API void              priel_swipe_action_set_icon_name            (PrielSwipeAction *self, const char *icon_name);
PRIEL_API const char       *priel_swipe_action_get_action_name          (PrielSwipeAction *self);
PRIEL_API void              priel_swipe_action_set_action_name          (PrielSwipeAction *self, const char *action_name);
PRIEL_API GVariant         *priel_swipe_action_get_action_target_value  (PrielSwipeAction *self);
PRIEL_API void              priel_swipe_action_set_action_target_value  (PrielSwipeAction *self, GVariant *action_target);
PRIEL_API void              priel_swipe_action_set_action_target        (PrielSwipeAction *self, const char *format_string, ...);
PRIEL_API void              priel_swipe_action_set_detailed_action_name (PrielSwipeAction *self, const char *detailed_action_name);
PRIEL_API PrielSwipeRole    priel_swipe_action_get_role                 (PrielSwipeAction *self);
PRIEL_API void              priel_swipe_action_set_role                 (PrielSwipeAction *self, PrielSwipeRole role);
PRIEL_API gboolean          priel_swipe_action_get_dismisses            (PrielSwipeAction *self);
PRIEL_API void              priel_swipe_action_set_dismisses            (PrielSwipeAction *self, gboolean dismisses);
PRIEL_API gboolean          priel_swipe_action_get_requires_distance    (PrielSwipeAction *self);
PRIEL_API void              priel_swipe_action_set_requires_distance    (PrielSwipeAction *self, gboolean requires_distance);
PRIEL_API gboolean          priel_swipe_action_get_enabled              (PrielSwipeAction *self);
PRIEL_API void              priel_swipe_action_set_enabled              (PrielSwipeAction *self, gboolean enabled);
```

The names are `AdwToast`'s: `title`, `action-name`, `action-target`, with the same three setters
for the target. The bin has no signal. An action is a `GAction` name with a target, and the bin
activates it with `gtk_widget_activate_action_variant` on itself. No `Ebb*` type, no distance and
no velocity is public.

Notes for the cases a table row cannot hold:

- **`requires-distance` is a yes or no and not a distance.** What a row shows is what it does: the
  icon at full strength means that letting go now runs the action, on every row alike. A distance of
  the app's own would need a second way to show where it is. *Measured* in Calls with the property
  unset: 30 px in 0.1 s on a row of 360 px placed the call.
- **`enabled` is a property and not read from the `GAction`.** GTK has no public call that tells
  a widget whether a named action is enabled, the action muxer is private. The app binds the
  property to its action's state. A strip that opened for an action that then did nothing would
  be worse than a side that stays shut.
- **One action object, many bins.** The bin only reads an action and listens for its changes, so
  an action without a target can sit on every row. A row with its own target has its own object,
  and a `GtkListView` factory sets the target when it binds the row.
- **Changing an action.** Any change takes effect at once at rest. On the open side during a
  swipe, a change of `enabled`, of `action-name` or of the object itself is M12. A new title, icon
  or role just shows.
- **The swapping action.** The demo's start action is one object whose title and icon the app
  changes in its handler, from Mark as Read to Mark as Unread. The handler runs at rest, M6, so
  nobody sees the swap.
- **The menu model.** An item for a disabled `GAction` is insensitive in a menu by GTK's own
  doing, so the model does not follow `enabled`.

The seam (`src/priel-swipe-bin-private.h`) puts a bin into any row of the state table without a
touch: side, offset, exited and collapse fraction. It reports the side, the offset, whether each
side would open for a touch now, and the running animation with its parameters. Tests read the
announcement through the hook of `priel_announce ()`. How a test file reaches the seam is P14's
code.

### Documentation paragraph

The class description, as it goes into the header:

> A bin that gives a row up to two actions, reached by swiping it sideways.
>
> Use `PrielSwipeBin` for the one or two things people do to a row over and over, such as
> deleting a message or marking it as read. Give each side one action. More than two actions, and
> anything rare, belong in the row's context menu only.
>
> A swipe is a shortcut for touchscreens and never the only way to reach an action. Put every
> action a swipe can trigger into the row's context menu as well, and give the common ones a
> keyboard shortcut. [property@Priel.SwipeBin:menu-model] holds the items for that menu, so the
> two cannot drift apart.
>
> Set [property@Priel.SwipeAction:dismisses] for an action that removes the item, and remove the
> item when the action is activated. Offer Undo in a toast instead of asking for confirmation. Use
> `PRIEL_SWIPE_ROLE_DESTRUCTIVE` only for actions that destroy something.
>
> A quick flick commits after a few pixels. Set [property@Priel.SwipeAction:requires-distance] for
> an action that cannot be undone, such as a call.
>
> Put the bin directly into the row and add the `flush-rows` style class to the list, so that
> the action's colour reaches the row's edges.
>
> On a page that can be navigated back from, a swipe from the start edge goes back and the start
> action is not offered. Put the action people need on every page at the end.

## Accessibility

| Decision | Value | Reason |
|---|---|---|
| Role of the bin | `GTK_ACCESSIBLE_ROLE_GROUP`, no name | libadwaita's role for a container that adds no meaning. A group without a name is passed over |
| Strip | the image has `GTK_ACCESSIBLE_ROLE_PRESENTATION` | It repeats what the finger is doing, and the announcement says the rest |
| Menu | `menu-model`, so the pointer and keyboard path exists by construction | Convention is what failed in the widget this replaces: the menu and the swipe were written twice |
| Accessible actions | `swipe.start` and `swipe.end`, with no workaround. GTK exports a widget's own actions as accessible actions (`add_muxer_actions`, `gtk/a11y/gtkatspiaction.c:844`, GTK 4.24.1, and through AccessKit since 4.24, MR !10245) | They are widget actions already. Only enabled actions without a parameter are exported, and only while the widget is sensitive, which is why both take none |
| What they are called | the action's own name. GTK has no field for a label or a description here | So the path with words is the menu, and the accessible actions are the path for tools |
| Announcement | the action's title without its mnemonic, through `priel_announce ()` on the bin, `GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM`, at M6 and M9 just before the action is activated | Medium is polite, and `AdwToastOverlay` uses it. Before and not after, because the handler may destroy the row |
| Not announced | an activation without a gesture, M15, and a cancel | The person chose the item by its name. A cancel changed nothing |
| Result | the app announces it | Only the app knows it. A toast is announced by its overlay already |
| Keyboard | nothing on the bin. It takes no focus, has no tab stop and installs no shortcut | The row has the focus and the app has the shortcuts, Delete in the demo |
| Pointer | no drag unless `allow-mouse-drag` is TRUE. The menu is the pointer's path either way | See "The gesture" |
| Touch targets | none | Nothing in the strip can be tapped |
| Reduced motion, animations off | the two columns of the motion table | |
| High contrast | the rule under "Armed" | |
| RTL | start and end follow the bin's text direction: the sides, the edge the icon sits at and the tracker. An icon with a direction mirrors if the theme has its `-rtl` form, which GTK looks up first (`gtkicontheme.c:2196`) | The demo's three icons have no direction |
| Large text | the icon stays 16 px, `-gtk-icon-size` is in pixels. The row grows with its text and the icon stays centred in it. The arm distance does not change | A distance for the thumb does not depend on the font |

Strings, gettext domain `priel`: none. Everything the bin says is the app's title, so the app's
translation covers it. The demo's titles are in [demo.md](demo.md), scene 2.

P14's a11y tests assert the role, the items of `menu-model` for zero, one and two actions and
after a change of title, the two accessible actions and their enabled state, the text and
priority of the announcement for both kinds of commit, its absence for M15 and for a cancel, and
the icon's size and centre with the text scale doubled.

## Follow-ups for other phases

These are outside this file and are in the P13 report:

- **demo.md, the message list.** Its rule `.message-list > row .message` gives the content its
  padding in every scene. In scene 2 the content node already has it from `rich-list flush-rows`,
  so the demo's rule must match the direct child only (`> .message`), and the list of scene 2
  takes the two classes. The rows stay pixel for pixel the same.
- **P17, nesting.** Row, holder, bin, content, see "With a context menu". `context-bin.md` gives
  the holder `border-radius: inherit` and repeats the `flush-rows` rules with the holder between
  row and bin.
- **P14, the tracker.** The bin sets the origin at the first `update` after `begin`. It marks the
  tracker as settling only while M4 or M12 runs, so that M10 is the only interrupt. A touchpad's
  release velocity is in scroll units and is divided by the preset's base distance.
- **P14, the preset.** `priel_adwaita_preset ()` is not changed and `ebb_settle_direction` is not
  called. A test asserts that a flick back from an open row cancels.
- **P14 or P21, the loader.** As under "CSS nodes and stylesheet".
- **P16, on the device.** The arm distance, rule 2's 32 px strip, the strength of the two haptics, the icon
  14 px from the edge, and the half second between a dismissing release and the Undo toast.
- **Concept §8.1.** It says 18 px for the icon's inset and "ease-out" for the armed step. This
  file says 14 px, 12 px in a rich list, and the curve of rows and buttons. The concept lives in
  another repository and is corrected there.
- **0001.** The prototype let a second touch take a committed action back. The widget does not,
  M11.

## Decisions for sign-off

Pascal approved these on 2026-11-25 by delegation, as recommended. The approval is provisional
until the device review in P16.

1. The strip is drawn only where the content has left. Nothing lies under a row at rest.
2. Host pattern: the list class `flush-rows`, row padding 0, the padding back on the content node.
3. Corners: `border-radius: inherit` on the bin and `overflow: hidden`. No rule on the row.
4. Roles: accent by default, destructive, success, warning. No error.
5. Icon 16 px, fixed at the edge, 14 px in, 12 px in a rich list, clipped while the strip is
   narrower. No text in the strip.
6. Armed: icon from `--dim-opacity` to full, 200 ms, the curve of rows and buttons. Under high
   contrast it waits at `--disabled-opacity`, the same rule as the refresh view.
7. A reversal cancels. The other side never opens in the same touch, and Ebb's preset is unchanged.
8. Against the back swipe: rule 2 of decision 0001. On a page that can go back, the start side
   does not open for a touch that starts in the 32 px strip along the navigation view's leading
   edge; anywhere else on the row both sides work.
9. The claim travel is swallowed. The content never jumps at the claim.
10. A flick commits before the arm distance and a flick back cancels. The icon goes to full
    strength at such a commit. Revised 2026-12-24: an action can ask for the distance.
11. The action runs after the movement: after the spring back, or after exit and collapse, about
    half a second after the release. Then the Undo toast appears.
12. A committed action cannot be taken back by a second touch. A cancel that is still springing
    back can be caught.
13. The same action from the menu or a key animates nothing.
14. Under reduced motion the collapse jumps and the springs stay.
15. No mouse drag by default. The boolean property `allow-mouse-drag`, default FALSE, turns it on, as `AdwSwipeTracker:allow-mouse-drag` does. Revised 2026-11-26: the first version had no property.
16. Haptics: `armed` once per gesture, `commit` at the release, nothing on a cancel.
17. The bin has no string. It announces the action's title, and its `menu-model` gives the app
    the menu items.
18. `PrielSwipeAction` has an `enabled` property, beyond what decision 0001 lists.
19. With a context menu the holder is outside and the bin inside.

For the device review in P16, on decision 11: the wait is the price of an animation that a list
model cannot interrupt. If half a second feels late for Undo, the collapse is what to shorten, and
the exit stays.

Signed off: 2026-11-25 (Pascal, by delegation: as recommended; provisional until P16)

Signed off: 2026-11-26 (Pascal, decision 15 revised: `allow-mouse-drag`, default FALSE; relayed in chat)
