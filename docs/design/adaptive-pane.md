# `PrielAdaptivePane`, specified

One detail view beside a main view, shown in the place the window has room for: inline, in a
dialog, or in a bottom sheet. P88 builds the widget from this file and chooses nothing. A gap here
means stop and report.

Written 2026-12-04 by `paid-opus` with Fable (plan phase P87) from one hand-written version, read
as an input and not copied: `@gjsify/adwaita-extended`'s `AdaptivePane`, `adaptive-container` and
`size-class` with their stories (gjsify `origin/main`), and its hosts, Reminder's board, task and
calendar views. Curlew uses no pane. Every value comes from
[adwaita-vocabulary.md](adwaita-vocabulary.md), section "Chip and pane (read for P87)" unless
another is named. *Measured* means stock widgets under `dev/headless-run` with GTK 4.24.2 and
libadwaita 1.10.0, font Adwaita Sans 11, at the window size named with the number.

Extended 2026-12-24 by the orchestrating session (Opus 5.6) for issue #21 with a fourth presentation,
`popover`. It is in its own section, "The popover"; the rest of this file is about the other three.
Extended the same day for #37: the height that follows the content, and `initial-focus`.

**Kind:** upstream candidate (decision 0009, M2). The pane does not know what it shows.

## The widget in one paragraph

`PrielAdaptivePane` holds a main child, which is always shown, and a pane: a header with a title
and a close button over one content child from the host. The pane is closed or open. Open, it
stands in one of three presentations that the host selects, normally from its window's
breakpoints: a 360 sp column at the end of the main child, a floating dialog, or a bottom sheet.
Changing the presentation while the pane is open moves the same widgets and keeps the focus.

## Three presentations, two containers

| Presentation | Size class | Container | Modal |
|---|---|---|---|
| `inline` | wide, from 1024 sp | a second child of the pane widget, at the end | no |
| `dialog` | medium, 600 to 1023 sp | an `AdwDialog` with `presentation-mode` `AUTO` | yes |
| `sheet` | compact, under 600 sp | the same `AdwDialog` with `BOTTOM_SHEET` | yes |

The phase file names an `AdwBottomSheet` at compact. It is one: `AdwDialog` builds an
`AdwBottomSheet` for its sheet mode (`adw-dialog.c:512-523`). The TS widget wraps the main child
in a bottom sheet of its own; this spec does not, decision 2. What that gives up is the drag
handle. What it gains is *measured:* switching one dialog between its two modes keeps the focused
row focused, keeps the content mapped, emits no `closed`, and the content is at its new place on
the next frame.

`AUTO` at medium is deliberate. `AdwDialog` turns itself into a bottom sheet when the window is at
most 360 px high (`adw-dialog.c:24-25`), which is a phone held sideways: 720 px wide, so medium,
and too short for a floating dialog (*measured* at 700 × 360: a sheet from y 30). Its other
condition, 450 px of width, cannot hold at medium.

## The popover

For content that belongs to a button or to a place in the main child: the places of a weather app, the
details of an event. The child is the button, or the view with the events in it.

```
no breakpoint         presentation = sheet
min-width: 600sp      presentation = popover
```

It is a presentation of the pane and not a widget of its own, because everything else it needs was
here: content and title, `open`, `closed`, the sheet, and the move that keeps the focus.

| What | Rule |
|---|---|
| container | a `GtkPopover` with the pane as parent, stock look, with its arrow, below by default and flipped by GTK |
| points at | the whole child, or the rectangle of `set_pointing_to`, in the pane's coordinates |
| header | none. The title is the popover's accessible name. There is no close button, as in any popover |
| size | the content's. The 360 sp are for the other three |
| modal | yes, GTK's `autohide` |
| opening | `initial-focus`, or else the first control in the content, has the focus. Without a control the popover itself has it, so a screen reader reads its name and Escape arrives |
| closing by the person | Escape or a press outside; emits `closed` |
| focus after closing | to the widget that had it when the pane opened, in every way of closing. GTK's own Escape gives it to the popover's parent (`cascade_popdown`, `gtkpopover.c:2445`), so the pane has an Escape of its own there |
| motion | none, as in GTK |

- **It shows only while the pane is mapped.** A breakpoint hides what it changes for a frame, and a page
  can go and come back. The popover goes with the pane and comes back with it; `open` stays TRUE and
  nothing is emitted.
- **It needs a visible child to point at.** *Measured* with the child hidden and the pane still shown:
  the popover shows, at a pane of 0 × 0 px, and points at nothing. When the pane is hidden too it does
  not show. An app that hides the button, for instance because nothing is chosen yet, sets
  `presentation` to `dialog` for that time, also while the pane is open: that is a crossing like any
  other.
- **A press outside closes it and does nothing else,** also on the button that opened it. That is
  `autohide`.
- **Crossing** to and from every other presentation moves the same toolbar view, as in "Crossing a
  breakpoint while open". The scroll position, the text and the focus stay.
- **The selection in an entry** stays too, in all crossings. *Measured* before it was kept: `GtkText`
  selects all when the focus is moved to it, so the next key would have replaced what was typed.

## Breakpoints

The pane has no breakpoints of its own and reads no window size. It has a `presentation` property,
and the host sets it from `AdwBreakpoint` setters on its window, as it sets a split view's
`collapsed`. The default is `sheet`: the presentation that fits every window.

```
no breakpoint         presentation = sheet
min-width: 600sp      presentation = dialog
min-width: 1024sp     presentation = inline       added last
```

The values are the size classes' 600 and 1024, in `sp`. *Measured:* 1024 px → inline, 1023 →
dialog, 600 → dialog, 599 → sheet; the comparison is inclusive (`adw-breakpoint.c:191-197`) and
the breakpoint added last wins when two hold (`adw-breakpoint-bin.c:49`, `:432`). At 200 % text a
1024 px window is 512 sp and gets the sheet (*measured*). The mirror form, default `inline` with
`max-width: 1023sp` and `max-width: 599sp`, gives the same four results (*measured*).

The width is the window's, not the pane's. A pane that sits in a split view's content is narrower
than its window; the size class is still the window's, as in the TS hosts.

## Geometry

| What | Value | Measured at |
|---|---|---|
| inline pane width | 360 sp, a fixed request; the main child gets the rest | 1024 × 600: main 664 px, pane 360 px |
| inline border | 1 px on the pane's inner edge, drawn inside the 360 | `.sidebar-pane.end` |
| header | 46 px, the title centred, one button at the end | all three presentations |
| close button | 34 × 34 px, 6 px from the top and from the end edge | all three presentations |
| dialog width | 360 sp, the natural width of the dialog's child, updated with the text scale | 800 × 700: 360 px at x 220 |
| dialog height | the content's natural height, also when it changes | four rows: 289 px, centred at y 206; a fifth row: 344 px |
| dialog, long content | the window's height less 20 px above and below | forty rows at 800 × 700: 660 px from y 20 |
| sheet width | 360 px at least, the window's width at most, centred | 360 wide: 0 to 360; 599 wide: 120 to 480 |
| sheet height | the content's natural height, also when it changes | four rows at 360 × 720: 289 px, top at y 431 |
| sheet, long content | the window's height less 30 px at the top | forty rows at 360 × 720: 690 px; at 360 × 294: 264 px |

- **360** is the one width of all three. It is `AdwDialog`'s own minimum for its sheet
  (`adw-dialog.c:514`), the width of the stock about dialog, and the HIG's phone width
  (`guidelines/adaptive.rst`). Content laid out for a phone fits every presentation unchanged.
  The TS constants 480 × 520 for the dialog and a 70 % share with a 320 px floor for the sheet go;
  `AdwDialog` has its own rules for both, and they are the ones in the table.
- **`sp`.** The inline width and the dialog's `content-width` are 360 sp through
  `adw_length_unit_to_px`. Inline only exists from 1024 sp, so the main child keeps 664 sp.
- **The dialog has `follows-content-size`.** Without it `AdwDialog` measures the height once, when it
  gets its child, and a search that finds more than the list had scrolls in the old height (#37). With
  it `content-width` no longer counts and the dialog is as wide as its child would like to be, so the
  child is a bin whose natural width is the 360 sp.
- **A new height is glided to,** on the navigation spring (1, 1, 1000), clamped, in the sheet and in the
  dialog. libadwaita takes a new height at once, and after a page change only when the page is there. On
  the 6T Pascal called that a jerk (2026-12-24, menu sheet, a submenu of one row). *Measured* headless, 515
  to 130 px: 1 frame before, 16 frames now, the largest step 74 to 78 px.
  - Of an `AdwNavigationView` the visible page counts, not the one that leaves, so page and height move
    together.
  - On the way the content has the larger of both heights and is cut off below. Nothing in it is
    squeezed or shows a scrollbar for a moment.
  - A change on the way turns around where it is, with its velocity.
  - At once, without a way: the first height, another window width, reduced motion, animations off, and
    a change that cannot be seen because the sheet is as high as the window allows.
- **Height follows the content,** so the host's content scrolls itself: a `GtkScrolledWindow`
  with `propagate-natural-height`, as in the references. The pane adds no scrolled window.
- **A swipe on the content** of a sheet scrolls it. Where a touch begins with the content at its top, a
  swipe down moves the sheet instead and closes it, as on the header bar.
  - `GtkScrolledWindow` claims every touch that moves by the drag threshold, also one that has nothing to
    scroll (`gtkscrolledwindow.c`, `scrolled_window_drag_update_cb`), so with stock alone no swipe on a list
    that scrolls would close its sheet. Pascal found that on the 6T (2026-12-25, Places).
  - The dialog's bin sees the touch first. At the drag threshold (8 px), if the finger went down more than
    sideways, it has the scrolled windows under the finger leave the touch: a `GtkScrolledWindow` by
    `kinetic-scrolling` FALSE until the touch is over, a `PrielScrollView` by denying its own gesture.
  - Every scroller under the finger has to be less than a pixel from its top. A touch that scrolls to the
    top goes no further, and one that catches a list on the move holds it.
  - A `PrielRefreshView` under the finger keeps the swipe, since a pull is its own.
  - Not in the floating dialog, which cannot be swiped, and not for a mouse or a touchpad.
- **Minimum size.** With the pane open inline, the widget's minimum width is the main child's
  plus 360 sp. In the other two presentations and closed it is the main child's.

## The pane's parts

An `AdwToolbarView` with one top bar: an `AdwHeaderBar` with both title-button properties FALSE,
an `AdwWindowTitle` showing the pane's `title`, and one flat `window-close-symbolic` button packed
at the end. The host's content is the toolbar view's content. This one toolbar view is the thing
that moves between the inline place and the dialog.

The close button is the pane's own in every presentation. Inside an `AdwDialog` a header bar with
title buttons shows a close button by itself, *measured* at the very same place (x 540, y 162 in an
800 × 600 window, both 34 × 34). The pane does not use it, because inline there is none, and one
button that exists everywhere keeps its focus across a change of presentation. It is flat where
the stock one is a filled circle, decision 6.

Inline, the toolbar view carries the classes `sidebar-pane` and `end`, the two an
`AdwOverlaySplitView` puts on an end sidebar (`adw-overlay-split-view.c:737`, `:1529`). They give
`--sidebar-bg-color`, `--sidebar-fg-color` and the 1 px inner border, mirrored in RTL and
strengthened under high contrast (`widgets/_sidebars.scss:1-37`). The classes are removed while
the toolbar view is in the dialog. There is no separator widget.

## Why not a split view inline

The comment in `adaptive-pane.ts` says a split view inside the window's own split view measures
its content with a nonsense width, and logs `gtk_widget_size_allocate(): … width -2147482688`.
Checked again on GTK 4.24.2 with libadwaita 1.10.0, an `AdwOverlaySplitView` with its sidebar at
the end, constructed with `show-sidebar` FALSE and shown 300 ms after the window:

| Arrangement, 1024 × 600 | Runs with the warning | Width in the warning |
|---|---|---|
| inside an `AdwOverlaySplitView` | 3 of 5 | −2147482880 |
| inside an `AdwNavigationSplitView` | 2 of 5 | −2147482880 |
| not nested at all, 360 sp sidebar | 3 of 11 | −2147482624 |
| not nested at all, default widths | 2 of 6 | −2147482624 |
| sidebar shown from the start, then hidden and shown | 0 of 3 | – |
| the outer view collapsed and expanded | 0 of 4 | – |

The warning still exists, 7 to 12 times per run that has it, for an `AdwBin` of the split view,
while the sidebar is revealed. The comment's cause does not hold: nesting is not needed. The
width is `INT_MIN` plus the split view's own width (768 nested, 1024 alone; the comment's number
is `INT_MIN` + 960), and it comes on the first reveal of a sidebar that was built hidden, in some
runs and not in others. The final layout was right in every run: pane 360 px, main the rest.

A pane is built closed and opened later, which is exactly the failing order. So the inline place
stays a plain second child, as in the TS widget, for a reason that is now measured. Nothing is
lost: the inline pane never overlays and never collapses, because below wide it is a dialog.

## States

The inline rows have references built from stock widgets in `tests/reftests/adaptive-pane/`,
written by `gen-ref.py` there. P88 renders each at 1024 × 600 and compares, in light, dark, `hc`,
`hc-dark` and RTL; in RTL the pane is at the left and its border on its right edge. The dialog and
sheet rows have no picture: the widget's container there is `AdwDialog` itself, and a reference
could only be the same dialog. P88 holds those rows to the geometry table by a measuring test, at
the window sizes of the table, at 100 % and 200 % text.

| State | Input | Shows | Held by |
|---|---|---|---|
| `closed` | nothing open, any presentation | the main child alone, full width | reference |
| `inline` | open, `inline`, four rows | main 664 px, the pane 360 px with header, close button and border | reference |
| `inline-long` | open, `inline`, forty rows | the same; the content scrolls under the header | reference |
| `dialog` | open, `dialog`, 800 × 700 | a floating 360 px dialog over the dimmed main child | measuring |
| `dialog-short-window` | open, `dialog`, 700 × 360 | `AdwDialog`'s sheet, by its own rule | measuring |
| `sheet` | open, `sheet`, 360 × 720, four rows | a sheet as high as its content | measuring |
| `sheet-long` | open, `sheet`, 360 × 720 and 360 × 294, forty rows | a sheet up to 30 px under the top edge | measuring |

## CSS nodes and stylesheet

```
adaptive-pane
├── <the main child>
├── popover                               once it was shown as one
└── toolbarview.sidebar-pane.end          while open inline; otherwise the dialog's or popover's child
    ├── headerbar
    │   ├── windowtitle
    │   └── button.flat                   close
    └── <the content>
```

No rule. The 360 sp are requested in the widget's measure, because CSS has no `sp`; everything
drawn is libadwaita's: the sidebar classes, the header bar, the dialog and its sheet with their
radius, shadow and dimming.

## Opening, closing, and who says so

- **Open** takes a content child and a title. Opening while open replaces both in place: no
  animation, no `closed`, the container untouched.
- **Close by the host** closes without a signal.
- **Close by the person** emits `closed` once, after which the pane is closed: the close button,
  Escape, a press on the dimmed area, or swiping the sheet down. The first works everywhere, the
  second everywhere with the focus inside the pane, the last two are `AdwDialog`'s.
- **The dialog and the sheet leave with their content**, whoever closes. *Measured:* `AdwDialog`
  emits `closed` as its animation begins and unmaps 120 ms (dialog) to 207 ms (sheet) later, so the
  pane takes the toolbar view back at the unmap. Opened again before that, it takes it back at once.
- The pane keeps its content child after closing until the host sets another or clears it.

## Focus

- **`initial-focus`** names the widget in the content that has the focus first, in every presentation
  but `inline`. Without it GTK takes the first control. In a pane that begins with a search that is the
  entry, and a phone opens its keyboard over the list. The widget has the focus from the beginning, so
  the entry never gets it for a moment. A hidden or insensitive widget is passed over. It counts when
  the pane opens, and when it comes from inline with the focus outside of it; every other crossing
  keeps the focus where it is.
- **Opening as dialog or sheet** moves the focus into the pane and gives it back to the widget
  that had it when the pane closes. Both are `AdwDialog`'s (*measured:* focus inside after
  `present`, back on the opener after `close`).
- **Closing inline** gives a focus that is inside back to the widget that had it when the pane
  opened, in whatever place it opened.
- **Opening inline** moves no focus. A person walking a list with the arrow keys sees the pane
  follow the selection and stays in the list. The pane remembers the window's focus widget at the
  moment it opens.
- **Closing inline** matters only when the focus is inside the pane. Then it goes to the
  remembered widget if that is still mapped and focusable, and otherwise the pane calls
  `gtk_widget_grab_focus` on the main child.
- **Tab order inline:** the main child, then the pane's header, then its content.

## Crossing a breakpoint while open

`presentation` may change at any time. Closed, only the value changes. Open:

| From → to | What the pane does | Focus | Motion |
|---|---|---|---|
| `dialog` ↔ `sheet` | `adw_dialog_set_presentation_mode` on the open dialog | stays where it is (*measured*) | none: at the new place on the next frame (*measured*) |
| `inline` → `dialog` or `sheet` | takes the toolbar view out of the inline place, drops the sidebar classes, makes it the dialog's child, presents the dialog | see below | the dialog's stock opening |
| `dialog` or `sheet` → `inline` | hides the dialog, takes its child, force-closes it, puts the toolbar view inline with the sidebar classes | see below | none |

- **The focus across a move.** Before it moves the toolbar view, the pane notes the window's
  focus widget if it is inside the toolbar view. After the move it grabs the focus for that same
  widget. Going into the dialog with the focus in the main child, `AdwDialog` moves it into the
  pane, because a modal pane must have it; the dialog's return target is then the widget in the
  main child. Going inline with the focus inside, it stays inside.
- **The focus across a breakpoint** that leaves the pane where it is, as when a phone is turned (#40). An
  `AdwBreakpointBin` hides its child for a frame. The window's gives the focus back to its own content; to an
  open dialog it does not, and `AdwDialog` focuses its first control, the close button (*measured*). So the
  pane gives the focus back when its toolbar view is mapped again in the same place within 3 frames, with
  the cursor and the selection of an entry.
- **Hiding before force-closing** is needed. *Measured:* a dialog that loses its child and is
  force-closed stays mapped for 60 to 120 ms and shows an empty card on the dimmed window; hidden
  first, it is unmapped at once and the window is plain on the next frame.
- **No `closed`** on any crossing, and the pane's `open` does not change. The dialog's own
  `closed` during a move is the pane's doing and is not passed on.
- **The scroll position** of the host's content is the host's widget's and survives, since the
  content is never rebuilt.
- **A sheet being swiped** when the presentation changes is treated as open: the swipe ends with
  the move.

## Keys

| Key | Where | What happens |
|---|---|---|
| Escape | focus inside the pane, any presentation | closes, emits `closed`. Inline it is the pane's own shortcut on the toolbar view; in the dialog it is `AdwDialog`'s (`adw-dialog.c:633`) |
| Escape | focus in the main child, inline | passes |
| Space, Enter | the close button | closes, emits `closed` |
| F9 | anywhere | not the pane's. The HIG gives F9 to a utility pane's toggle (`patterns/containers/utility-panes.rst`); the pane has nothing to show until its host opens it, so the host owns the key if it wants one |

## Motion

Priel animates nothing in the pane. The moving parts are `AdwDialog`'s.

| Trigger | Property | From → to | Driver | Clamp | Reduced motion | Animations off |
|---|---|---|---|---|---|---|
| open or close, `dialog` | scale and opacity of the card, opacity of the dimming | 0.8 and 0 ↔ 1 and 1 | `AdwFloatingSheet`'s spring (0.62, 1, 500) | – | damping 1.0 and a fade without the scale | jumps |
| open or close, `sheet` | the sheet's offset, opacity of the dimming | below the edge ↔ in place | `AdwBottomSheet`'s spring (0.8, 1, 400) | – | damping 1.0, a fade | jumps |
| swipe on the sheet, or down on its content at the top | the sheet's offset | follows the finger | `AdwSwipeTracker`, then the same spring | open ↔ closed, overshoot upwards | the finger still moves it | the same, the release jumps |
| open or close, `inline` | the pane's presence | absent ↔ 360 sp | none, the next layout | – | same | same |
| `dialog` ↔ `sheet` while open | place and shape | – | none | – | same | same |
| `inline` → modal while open | – | – | the first or second row, as an opening | – | as that row | as that row |
| modal → `inline` while open | – | – | none | – | same | same |
| pointer on the close button | background | – | CSS, 200 ms `$ease-out-quad` | – | runs | jumps |

The inline pane jumps. An animated width lays the main child out on every frame for a change the
person asked for with one click, and a second sliding edge beside the window's own split view
would be the only one Priel drives. The alternative is in decision 7.

## API shape

Not an API promise: no `PRIEL_AVAILABLE_IN_*` before v1's API gate. P88 needs these and no more.

| Member | Meaning |
|---|---|
| `child` | the main child, always shown |
| `presentation` | `sheet`, `dialog`, `inline` or `popover`; default `sheet`; set by the host's breakpoints |
| `get_pointing_to`, `set_pointing_to` | the rectangle that the popover points at, or none for the whole child |
| `content` | the pane's content child |
| `title` | the pane's title, plain |
| `initial-focus` | the widget in the content that has the focus when the pane opens; default none, the first control |
| `open` | read and write, notified on every change. Setting it FALSE is the silent close |
| signal `closed` | the person closed the pane. Not emitted for the host's own close or for a change of presentation |

The pure rules of `size-class.ts` and `adaptive-container.ts` (which class for which width, which
presentation for which class) become C vectors in P88's `core` test and are not part of the
widget: the host's breakpoints do that work at run time.

## Strings

Gettext domain `priel`. One string, "Close", the close button's tooltip and accessible name. The
msgid is in the catalogue already; the German entry is checked in P88's commit. The title is the
host's.

## Accessibility

- **Roles.** As dialog or sheet the container is `AdwDialog`, role `GTK_ACCESSIBLE_ROLE_DIALOG`
  (`adw-dialog.c:1290`), named by the dialog's `title`, which the pane keeps equal to its own.
  The toolbar view is `GTK_ACCESSIBLE_ROLE_GROUP`. Inline it is `labelled-by` the window title
  widget in its header; in the dialog that relation is reset, so the name is not read twice.
- **Announcement.** Opening inline moves no focus, so the pane announces its title at
  `GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM`. As dialog or sheet the focus move announces it.
- **The close button's** name is "Close".
- **Large text.** The breakpoints are in `sp`, so 200 % halves the class: a 1024 px window gets
  the sheet (*measured*), a 1600 px window the dialog, and inline starts at 2048 px. The header
  stays 46 px and the close button 34 px. The inline width and the dialog's width
  double with the text, so the content keeps the line lengths it has at 100 %. At 360 × 294 the
  sheet is 264 px high and its content scrolls.
- **RTL.** The inline pane is at the left, its border on its right edge by the stock rule; the
  close button is at the header's left. Dialog and sheet are centred and do not mirror.
- **Reduced motion.** The sheet and the dialog lose their overshoot and fade, as libadwaita does
  it (`adw-bottom-sheet.c:213-216`, `:1766`; `adw-floating-sheet.c:482`). The pane adds nothing
  to reduce.
- **High contrast.** The inline border becomes `$border_color`; the sheet gets its outline. Both
  are stock.
- **Keyboard only.** The pane opens by the host's own control; Escape or the close button closes
  it in every presentation.

## Findings

1. **The warning is real, its recorded cause is not.** See "Why not a split view inline". The
   TS comment's "320…420" for the sidebar's range is not libadwaita's either: the defaults are
   180 and 280 sp.
2. **One dialog does what the TS widget does with two containers.** The TS widget moves its shell
   between an `AdwBottomSheet` and an `AdwDialog` and loses the focus on the way. `AdwDialog`'s
   `presentation-mode` makes the same change in place.
3. **No drag handle.** `AdwDialog`'s sheet has none (`adw-dialog.c:521`) and offers no way to ask
   for one. A finger can still swipe it down; a mouse cannot drag it and uses the close button.
   With a handle, `AdwHeaderBar` would hide the title (`adw-header-bar.c:482-486`), which is why
   the TS widget needed extra space above its header.
4. **The input's sizes are not Adwaita's.** 480 × 520, a 0.7 share, 320 and 14 px appear nowhere
   in the vocabulary. They are replaced by 360 and by `AdwDialog`'s own sizing.
5. **`sidebar-pane` is not a documented style class.** libadwaita sets it from its split views
   and does not list it among the public classes. The pane uses it because it is the only source
   of the sidebar colours and border together. If it changes, the inline references fail and say so.
6. **The vocabulary had no entry** for `AdwBreakpoint`, the size classes, `AdwDialog`,
   `AdwBottomSheet`'s sizes or `AdwOverlaySplitView`. They are recorded now.
7. **A modal dialog at medium.** The HIG wants a utility pane to overlap the main view when width
   is short and names `AdwOverlaySplitView`. The TS widget and this spec use a dialog instead: a
   detail that is opened, read and closed, not a pane that stays. The HIG's overlay is ruled out
   inline by finding 1 and would be a fourth presentation otherwise.
8. **No hint when the host forgets its breakpoints.** The default `sheet` then shows a sheet on a
   wide window: usable and plainly wrong, which is the better failure than a 360 sp column in a
   360 px window.

No value was added: nothing in `src/stylesheet/tokens.css`, no preset field.

## Follow-ups for other phases

- **P88.** The widget; the references' test-side `.ui` files; the measuring test for the dialog
  and sheet rows; a `display` test that opens the pane, focuses a row in it and crosses 600 sp and
  1024 sp in both directions, asserting the focused widget, no `closed`, and no empty dialog
  frame; a test that the inline first open logs no allocation warning; the `core` vectors.
- **P97.** Reminder's three views set `presentation` from breakpoints on the window instead of
  forwarding a size class, and drop their own handling of the sheet.
- **By hand, upstream.** Finding 1 goes into an issue in our repository for Pascal to file, with
  the table above.
- **Device review.** Finding 3: whether a sheet without a handle is found by the thumb.

## Decisions for sign-off

1. **Three presentations: inline from 1024 sp, dialog from 600 sp, sheet below.** Recommended, as
   the TS widget. The alternative is two, sheet below 1024 sp, which puts a phone's sheet on a
   tablet.
2. **One `AdwDialog` for dialog and sheet.** Recommended: the focus, the mapping and the modal
   handling survive a crossing, measured. The alternative is the TS widget's own `AdwBottomSheet`
   around the main child, which has a drag handle and loses the focus.
3. **`AUTO` at medium.** Recommended, so a short window gets the sheet by libadwaita's rule. The
   alternative is `FLOATING` always, a dialog cut off in a 360 px high window.
4. **The host's breakpoints set `presentation`; the default is `sheet`.** Recommended. The
   alternative is the default `inline` with `max-width` conditions, which follows
   `AdwOverlaySplitView`'s `collapsed` and fails worse when forgotten (finding 8).
5. **360 sp everywhere.** Recommended. The alternative is the TS sizes, 480 × 520 and a 70 %
   sheet.
6. **The pane's own flat close button in all three.** Recommended. The alternative is the dialog's
   stock close button and an own one only inline: the stock look in the dialog, and a button that
   is replaced, with its focus, on every crossing of 1024 sp.
7. **The inline pane is a plain second child and jumps.** Recommended. The alternative is to
   animate the width with the split view's spring (1, 0.5, 500).
8. **Inline, the pane looks like a sidebar** by the classes `sidebar-pane` and `end`. Recommended.
   The alternative is the TS widget's `GtkSeparator` and the window's own background.
9. **Opening inline moves no focus and announces the title; modal opening moves it.**
   Recommended. The alternative moves the focus into the pane always, which breaks arrowing
   through a list that has its detail beside it.
10. **`closed` only for the person's close; Escape closes inline too, with the focus inside.**
    Recommended, as the TS widget, plus the key. The alternative is a notify on `open` alone.
11. **Hide the dialog before force-closing it on the way inline.** Recommended, measured. The
    alternative shows an empty card for about 100 ms.
12. **Only the inline rows have reference pictures.** Recommended. The alternative is a picture of
    `AdwDialog` compared with itself.

## What libadwaita would have to accept

A widget that owns an `AdwDialog` and decides when to use it, which no libadwaita widget does: its
adaptive widgets change their own layout and leave dialogs to the application. It would also have
to accept a utility pane that is modal below 1024 sp, against the HIG's overlay, or give
`AdwOverlaySplitView` the dialog and sheet presentations instead, which is the likelier home. It
would want the breakpoints inside the widget or none at all, a drag handle for `AdwDialog`'s sheet,
`sidebar-pane` made public, and the allocation warning of finding 1 fixed first.

Signed off: 2026-12-04 (orchestrating session, by delegation per 0008: all twelve as recommended; the sheet without a handle goes to the device review)
