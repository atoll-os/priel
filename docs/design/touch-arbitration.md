# Touch arbitration, specified

Which gesture gets a touch when more than one wants it. Written 2026-11-27 by `paid-opus` with
Fable (plan phase P50), against Priel at `5338ce8` with P33 on main, GTK 4.24.1 and libadwaita
1.10.0. This file fixes no look, no value and no API. Every distance and time in it belongs to a
setting or to a widget's own spec, and is cited from there.

Line numbers in `gtk*.c` are those of the reference checkout `scroll-view.md` cites. Line numbers
in `src/` and `behaviour/` are Priel's at `5338ce8`.

## The rule

**One touch has one owner. The owner is the first gesture that claims the touch, and it keeps the
touch until the finger lifts or the system cancels it. A gesture claims only what it can act on,
and it decides once.**

This is the rule of `scroll-view.md` § "Meeting the others" ("a touch belongs to the first gesture
that claims it, ancestors decide before descendants on the same event, and each gesture decides by
direction at its own threshold"), with two halves written out that its table did not need. A
gesture that has nothing to do in a direction stays out of it, so the touch reaches the next one.
A gesture that has decided never decides again, so content that follows a finger never changes
hands under it.

Three things can make a gesture the first one. They arrive in this order.

1. **Place, at touch-down.** The system takes its edge strip before the app sees the touch. Inside
   the app, a touch that lands on content in motion belongs to what moves it.
2. **Distance.** The scrolling family decides at the drag threshold, the tracker family at the
   larger tracker threshold. A drag passes the smaller one first, so scrolling is asked before
   swiping.
3. **Time.** A finger that has stayed inside the drag threshold for the long-press time belongs to
   the long-press family.

A touch that nobody claimed is a tap when it lifts, except a sideways one on a row with a swipe bin, which
is nothing (#49, [swipe-bin.md](swipe-bin.md), "The gesture").

**Kind ranks, depth only breaks ties.** The family a gesture belongs to sets when it is asked.
Inside a family, GTK's own delivery order decides. The scrolling family listens in the capture
phase, so the outer one is asked first. The tracker family and the long-press family listen in the
bubble phase, so the inner one is asked first. Neither order is Priel's choice, and no Priel
gesture works against it.

Four things follow, and the rest of this file applies them.

- **No claim is revised.** A finger that turns after the claim stays with the owner.
- **A loser shows nothing.** A gesture that never claimed has moved nothing, so there is nothing
  to take back.
- **A cancelled owner shows the way back.** Content it moved returns on the owner's own cancel
  motion and commits nothing.
- **Only the owner fires a haptic.**

## Terms

| Term | Meaning | Owned by |
|---|---|---|
| Touch | one finger from touch-down to its lift or cancel, one `GdkEventSequence` | GTK |
| Claim | `GTK_EVENT_SEQUENCE_CLAIMED`. GTK then cancels the touch for every descendant in the pick stack and denies or cancels it for every ancestor (`gtkwidget.c:12020-12032`, `:2360`, `:2382`, `:2405-2432`) | GTK |
| Step out | `GTK_EVENT_SEQUENCE_DENIED`. The gesture is done with this touch and the others go on | GTK |
| Owner | the gesture whose claim stands | this file |
| Pick stack | the widget under the finger at touch-down and its ancestors | GTK |
| Can act | the gesture has something to do in that direction for this touch. It answers at touch-down and the answer holds for the touch | each widget's spec |
| Drag threshold | `GtkSettings:gtk-dnd-drag-threshold` | `adwaita-vocabulary.md:193` |
| Tracker threshold | the swipe tracker's drag threshold, twice the drag threshold by default | `adwaita-vocabulary.md` § "Swipe tracker", Ebb's preset |
| Long-press time | `GtkSettings:gtk-long-press-time` | `context-bin.md` § "Input" |
| Scrolling family | gestures in the capture phase that decide at the drag threshold. `PrielScrollView`, `GtkScrolledWindow`, `PrielRefreshView` | `scroll-view.md`, `refresh-view.md` |
| Tracker family | swipe trackers in the bubble phase that decide at the tracker threshold. `PrielSwipeBin`, `PrielViewPager`, `PrielMediaViewer`, `PrielSidebarGesture`, `AdwNavigationView` | `swipe-bin.md`, `behaviour/ebb-swipe-tracker.c:133-141`, `:371-372` |
| Long-press family | `EbbLongPress`, `PrielContextBin`, `PrielSelectionGesture` | `context-bin.md`, P53, P61 |
| Start side, end side | left and right in a left-to-right layout, mirrored in a right-to-left one. Every rule here is written in these terms and holds mirrored | `swipe-bin.md` |
| System strip | the compositor's edge strip on VibeOS | decision 0001, "The system back gesture" |
| The four rules | rule 1 automatic, rule 1 explicit, rule 2 and rule 3 of decision 0001. Rule 2 is in force (2026-11-30, P76) | `docs/decisions/0001-back-swipe-vs-row-swipe.md` |

## The claimants

One row per touch that two or more gestures can want. "0001" in the last column points at the row
of "The 0001 clause" that says what the row becomes under the other rules. A row without it reads
the same under all four.

| # | The finger | Claims | When | Gives up | The loser's other path |
|---|---|---|---|---|---|
| C1 | swipes across, starting in the system strip (VibeOS, portrait, shade closed) | the compositor | at its own slop, before any app threshold | every gesture of the app. The app receives `wl_touch.cancel` | the row's menu, the sidebar's button, the pager's switcher. Back itself has the Back button, Alt+Left and Escape |
| C2 | rests in the system strip for the compositor's rest time, then moves | whoever the rows below name. The compositor hands the touch to the app | as below | the compositor | none needed |
| C3 | lands on a list that is still moving: a fling, a bounce, a spring back | `PrielScrollView` | at touch-down (`src/priel-scroll-view.c:784-787`) | the refresh view, the row's swipe, every long press, the row's click. The touch stops the list and does nothing else | a second tap. On stock `GtkScrolledWindow` see finding 2 |
| C4 | lands on a scrollbar | the scrollbar | at touch-down. The scroll view steps out (`src/priel-scroll-view.c:754-757`, stock `gtkscrolledwindow.c:939-957`) | every gesture of the list | keys, the wheel |
| C5 | pulls down at the top of a list inside an eligible `PrielRefreshView` | `PrielRefreshView` | drag threshold, at least as much down as sideways (`src/priel-refresh-view.c:622-640`) | the scroll view (its drag is cancelled), the row's click and long press | the app's refresh action, which `refresh-view.md` § "Accessibility" requires |
| C6 | drags along an axis that scrolls, anywhere else | the scroll view, the outer one first when two scroll the same axis | drag threshold on the larger axis (`src/priel-scroll-view.c:816-830`) | the refresh view (stepped out), every tracker, every long press, the row's click | arrow keys, Page Up and Down, Home and End, the scrollbar, the wheel |
| C7 | drags sideways on a strip that scrolls sideways inside a vertical list or a pager page | the inner scroll view. The outer one steps out on the same event | drag threshold | the row's swipe, the pager, the back swipe. A scroll view asks whether the axis has range, never whether there is distance left (`axis_may_scroll`, `src/priel-scroll-view.c:231`) | the pager's switcher and keys |
| C8 | swipes a row towards a side that has an enabled action | `PrielSwipeBin` | tracker threshold, at least as much sideways as up or down | the pager, the sidebar gesture, the back swipe, the row's click and long press. The scroll view stepped out at the drag threshold (`src/priel-scroll-view.c:821-825`) | the row's menu (`menu-model`), `swipe.start` and `swipe.end`, the app's shortcut |
| C9 | swipes a row of a pushed page towards the end, the direction that pops | `AdwNavigationView`'s back swipe | tracker threshold | the row's start action, which does not open for this touch (`back_swipe_claims`, `src/priel-swipe-bin.c:355-364`). 0001 row R1 | the row's menu for the start action. Back has the Back button, Alt+Left, the Back key |
| C10 | swipes sideways on a pager page, on a row with no action that way or off any row | `PrielViewPager` | tracker threshold | the back swipe and the sidebar gesture, for as long as the pager has a page that way | the pager's switcher and keys, which P51 point 3 guarantees |
| C11 | swipes towards the end on the pager's first page | the back swipe on a pushed page, the sidebar gesture from its strip on a root page, else nobody | tracker threshold | the pager, which has no page that way and steps out | as C9 and C12 |
| C12 | swipes in from the start edge, sidebar collapsed and closed, root page | `PrielSidebarGesture` | tracker threshold, the touch started inside the gesture's swipe area | a row's start action, which does not open for a touch that starts there. 0001 row R2 | the sidebar's toggle button and the app's key for it. The row's menu for the start action |
| C13 | swipes in from the start edge, same tree, pushed page | the back swipe. It is the deeper tracker | tracker threshold | the sidebar gesture, the row's start action (0001 row R1) | the sidebar's toggle button |
| C14 | drags the open sidebar back towards its edge, or taps the dimmed content | the sidebar gesture, or `AdwOverlaySplitView`'s own click | tracker threshold, or the release | everything under the dim layer | Escape, the toggle button |
| C15 | rests on a control that has an `EbbLongPress` | `EbbLongPress` | long-press time | the context bin and the selection gesture above it, the control's own click | the second action as a menu item or a key, which the app owes |
| C16 | rests on a row inside a `PrielContextBin` | `PrielContextBin` | long-press time | the selection gesture above it, the row's click (the release activates nothing, `context-bin.md` § "Input"), the scroll view | secondary click, the Menu key, Shift+F10, `menu.popup`. Selection mode has its header-bar button and a "Select" item in this menu |
| C17 | rests on a row of a selection list with no context bin in between | `PrielSelectionGesture` | long-press time | the row's click, the scroll view | the header-bar button, Ctrl+click, Shift+click and the keys P53 names |
| C18 | rests until C17 claims, then drags without lifting | `PrielSelectionGesture`, the extending drag | it already owns the touch | nobody is left. The scroll view stepped out when the long press fired (`src/priel-scroll-view.c:926-933`, stock `gtkscrolledwindow.c:1058-1063`), and the trackers were denied by the claim | a tap on each row, Shift+click, Shift+arrow |
| C19 | drags in a list that is in selection mode, without resting first | the scroll view, as C6 | drag threshold | the selection gesture | as C6 |
| C20 | touches selectable text under an `EbbTextGuard` | whoever the rows above name for that drag, rest or tap. The guard never claims | as above | the label's own selection | on touch, "Select all" and "Copy" in the menu. A mouse drag, Shift+arrow, Ctrl+A and Ctrl+C work as before |
| C21 | touches a pinned header | for a drag, the scroll view or the refresh view as C5 and C6. For a tap, the header's own control or nobody | as above | the row hidden under the header, which is never picked | none lost |
| C22 | swipes sideways in `PrielMediaViewer`, picture at fit size | the viewer's paging | tracker threshold, more sideways than down | the viewer's dismiss | the dismiss has the close button, Escape and Back |
| C23 | drags down in the viewer, picture at fit size | the viewer's dismiss | tracker threshold, at least as much down as sideways | the viewer's paging | previous and next buttons, arrow keys |
| C24 | drags in the viewer, picture zoomed in | the viewer's pan, which is scrolling | drag threshold | paging and dismiss | the buttons and keys of C22 and C23, a double tap to zoom out |
| C25 | puts two fingers on the picture before either has claimed | the viewer's pinch | when the second finger lands | paging, dismiss, pan | a double tap, and a zoom path without a gesture that P57 owes (defect D3) |
| C26 | lifts within the click's own limits, no owner | the row's own click | at the lift | nobody | Enter or Space on the focused row |

## Precedence

Ranks 1 to 4 are decided by place and by the smaller threshold. Ranks 5 to 7 share one threshold
and one event. Rank 8 runs on the clock, so it comes before 3 to 7 for a finger that rests and
after them for a finger that moves. The two cannot meet, because a long press gives up at the same
drag threshold at which the scrolling family decides (`gtkgesturelongpress.c:167`).

1. **The compositor's edge strip.** It sees the touch before the app does and cancels the app's
   sequence. Nothing in a toolkit can outrank it, so every rule below is written to be right
   whether or not it exists.
2. **What claims at touch-down.** A scroll view whose content is moving, and a scrollbar. A finger
   on moving content means stop. If the stop waited for a threshold, the list would run on under a
   resting finger and the tap would hit a row the person never chose.
3. **`PrielRefreshView`.** It is the scroll view's ancestor in the capture phase and asks for a
   strictly narrower thing: down, at the top, eligible. Asked first, it costs scrolling nothing.
   Asked second, it could never happen, because the scroll view claims every vertical drag.
4. **Scroll views, the outer one first.** Scrolling is the most frequent gesture, so it has the
   smallest threshold and no condition a row can change. A list scrolls from anywhere on it,
   whatever its rows carry.
5. **`PrielSwipeBin`, where it can act and decision 0001 lets it.** It is the innermost tracker,
   and its second path, a menu, is the least visible of all. Whoever sits above it has a button.
6. **`PrielViewPager`, where it has a page that way.** It takes what the row did not want. Its
   second path is a switcher that is always on screen, so losing the drag on a row costs little.
7. **`AdwNavigationView`'s back swipe and `PrielSidebarGesture`, the deeper one first.** They take
   what the page's content left over. Both have a visible button.
8. **The long-press family, the innermost first.** `EbbLongPress` on a control, then
   `PrielContextBin` on the row, then `PrielSelectionGesture` on the list. The smaller the thing
   under the finger, the more specific the person's aim.
9. **The click.** It is what remains when nobody claimed. A claimed touch never activates.

`EbbTextGuard` and the pinned header have no rank. Neither ever claims.

## The decision procedure

A build phase implements its own line of this list and nothing else. Each line is an existing GTK
mechanism: the capture phase gives the order of step 3a and 3b, the bubble phase that of 3c and 4.

| Input | Read | What it is |
|---|---|---|
| `stack` | at touch-down | the pick stack, innermost first |
| `moving` | at touch-down | a scroll view in `stack` has a fling, a bounce or a spring back running (`anything_moving`, `src/priel-scroll-view.c:531`) |
| `can` | at touch-down, per gesture, then fixed | scroll view: the axes that have range. Refresh view: eligible, as `refresh-view.md` § "The gesture" lists it (`src/priel-refresh-view.c:599-610`). Row: the sides whose action is enabled, after the 0001 clause (`prepare_directions`, `src/priel-swipe-bin.c:855`). Pager: the directions that have a page. Back swipe: the page can pop. Sidebar gesture: collapsed, enabled, and the touch started inside its swipe area. Long-press family: it has a second action, a menu, or a list that can enter selection mode |
| `dx`, `dy` | at every motion | the displacement from the touch-down point, never from the previous event |
| `t` | on a timer | the time since touch-down |
| `T_drag`, `T_swipe`, `T_long` | at touch-down | the drag threshold, the tracker threshold and the long-press time of "Terms" |

1. **Touch-down.** If `moving`, the outermost moving scroll view claims. Stop.
2. **Touch-down.** If the innermost widget claims on press, as a scrollbar does and selectable
   text without a guard does, it owns the touch. Stop.
3. **Every motion event, until one gesture claims.** Ask in this order. A gesture that steps out
   is not asked again for this touch.
   1. The refresh view, if `can`. Once `hypot (dx, dy) ≥ T_drag` it claims if `dy > 0` and
      `dy ≥ |dx|`, and steps out otherwise.
   2. Each scroll view, the outermost first. Once `max (|dx|, |dy|) ≥ T_drag` its axis is the
      vertical one if `|dy| ≥ |dx|`, else the horizontal one. It claims if `can` has that axis,
      and steps out otherwise.
   3. Each tracker, the innermost first. Once `hypot (dx, dy) ≥ T_swipe` it claims if the travel
      along its axis is at least the travel across it and `can` has that direction, and steps out
      otherwise. When a vertical and a horizontal tracker of one widget both pass on an exact tie,
      the vertical one claims.
4. **The timer at `T_long`,** if nobody has claimed and neither `|dx|` nor `|dy|` ever passed
   `T_drag`. The innermost member of the long-press family with `can` claims. Every scroll view in
   `stack` steps out at this moment, whether or not anybody claims.
5. **The lift with no owner.** The innermost activatable widget's click, as stock.
6. **A cancel at any step.** See point 7 of "The ten points".

The output is one owner or nobody. Two owners for one touch is a defect of the phase that
produced the second one.

## The ten points

The brief's ten points, each with its rule and its reason.

### 1. The axis lock, once

**Rule.** A gesture measures the displacement from the touch-down point at the moment its own
threshold is first reached. It takes the touch if the travel along its axis is at least the travel
across it. The boundary is the diagonal, 45 degrees, with no dead zone and no second angle. On an
exact tie a vertical and a horizontal gesture both pass, and the order of the procedure decides,
which puts the vertical one first wherever one can act. The distance is the gesture's own
threshold, so the drag threshold for the scrolling family and the tracker threshold for the
tracker family. The claim is never revised. A
finger that turns after the claim moves the owner along whatever axes the owner can move, and
moves nothing else. The lock is on who owns the touch, not on what the owner may do with it, so a
view that scrolls both ways still pans freely once it has claimed (`apply_drag`,
`src/priel-scroll-view.c:700-717`).

`PrielMediaViewer` is this rule inside one widget and not a second rule. Its paging is a
horizontal tracker and its dismiss a vertical tracker with only the downward direction enabled.
Both decide at the tracker threshold, on the same diagonal, once. An upward drag at fit size
therefore belongs to nobody. A zoomed picture is a scroll view with range on both axes, so its pan
claims at the drag threshold in every direction and neither paging nor dismiss is asked, exactly
as in row C7. Paging returns when the picture is back at fit size.

**Reason.** The code already draws this boundary three times with the same test
(`src/priel-scroll-view.c:816`, `src/priel-refresh-view.c:625`,
`behaviour/ebb-swipe-tracker.c:133-141`), and `AdwSwipeTracker` has no angle parameter
(`adwaita-vocabulary.md` § "Swipe tracker"). A second angle would be a new value. No revision,
because GTK has no handover of a claimed touch: a claim cancels every other gesture in the pick
stack, and a cancelled gesture cannot get the touch back (`gtkwidget.c:12020-12032`). The refresh
view pins its gap at 0 on a reversal for the same reason. It is also the better behaviour. Content
that follows a finger must not change hands under it, and the correction for a wrong lock, lifting
the finger, costs less than content that jumps between two motions.

Stock `GtkScrolledWindow` draws a different boundary. See finding 1.

### 2. Nesting depth against gesture kind

**Rule.** Kind ranks first and depth second, as "The rule" has it. With a pager above a list above
a swipe row, a vertical drag is the list's, because the scrolling family is asked first. A
sideways drag is the row's on a side that has an enabled action. Every other sideways drag is the
pager's: a side without an action, a row without a swipe bin, a header, empty space. So the pager
reaches the page change on a row **only where the row has no action on that side**. It gets no
edge strip, no longer distance and no velocity.

Against the trackers above it, the pager claims for as long as it has a page that way. On its
first or last page it has nothing to do in the outward direction, so it steps out and does not
overshoot there. A back swipe therefore works from the pager's first page (C11). The answer does
not depend on what sits above the pager, so the same pager behaves the same in every tree.

**Reason.** This is what the bubble phase does unaided. The row is asked first, a side without an
action is denied (`swipe-bin.md` M14, `/swipe-bin-motion/m14-openable`), and the pager is asked on
the same event. The rule therefore needs no new mechanism and holds on stock GTK. An edge strip
for the pager would sit in the strip the system owns on VibeOS. A longer distance or a velocity
would give one drag two possible results, decided by how fast the finger happened to be, and would
be a new value. Android's `ViewPager` works the same way: it asks its children whether they can
move that way before it takes the drag (`ViewPager.canScroll`). The losers' other paths settle the
rest. The pager's switcher is always on screen, and the row's menu is behind a long press, so the
row is the one that must not lose its gesture.

The cost is real and is the app's choice. A page whose rows carry actions on both sides cannot be
paged by a drag on a row. P51's documentation paragraph says so.

### 3. The long press

**Rule.** One long press per touch, and the innermost member of the family that has something to
do gets it. In every tree that makes sense this reads `EbbLongPress` on a control, then
`PrielContextBin` on the row, then `PrielSelectionGesture` on the list. A member with nothing to
do does not claim, and the next one outward is asked. One widget carries at most one member.

The menu is the second path for all three, so an app that wants two of them on one widget does
this.

| The app wants | It does | The long press then |
|---|---|---|
| a menu and selection mode on a row | keeps the row in its context bin and adds a "Select" item that enters the mode with that row selected. The header-bar button enters it without any gesture | opens the menu |
| selection on the long press, and a menu too | leaves the row out of a context bin and gives it a visible menu button | enters selection mode |
| a second action and a menu on one control | puts the `EbbLongPress` on the control inside the bin, and lists the second action in the menu as well | fires the second action. The menu stays on secondary click, the Menu key and Shift+F10, and on a touch-only device its other items belong in the row's menu |
| a second action on a control inside a selection list | nothing special | fires the second action on the control, enters the mode elsewhere on the row |

**Reason.** It is the tracker family's order again, so there is one ordering principle and not
two. The smaller the thing under a resting finger, the more specific the aim. A menu can carry
the other two as items, while a mode or an action cannot carry a menu, so the menu is the one
that must be reachable. A menu is also the cheapest wrong guess: one tap outside closes it and
nothing has changed, while a second action has already happened. Android gives the long press on
a list row to selection. GNOME gives it to the secondary click (`context-bin.md` § "Input"), and
Priel is a GNOME library.

### 4. The top of a list

**Rule.** A pinned header is part of the scroll view's pane.

| When | The pinned header |
|---|---|
| the refresh gap opens | travels down with the list by the whole gap. It does not stay and it does not fade |
| the scroll view displaces the content past the top | travels with it |
| the scroll view displaces the content past the end | travels with it, as the scrollbar does |
| a finger drags on it | behaves as the list under it: the drag scrolls (C6), and at the top it pulls (C5) |
| a finger taps it | activates the header's own control if it has one, else nothing. The row hidden under it is never picked |
| a finger rests on it or swipes it sideways | reaches no row. A sideways swipe goes to the pager or the back swipe, if there is one |

For this the header must be a descendant of the scroll view, and of the `GtkScrolledWindow` that
the refresh view walks to. Finding 6 says what goes wrong otherwise.

**Reason.** The refresh view lays out its whole child lower (`refresh-view.md:29`), and the
indicator lies still beneath the list's upper edge. A header that stayed would cover the
indicator. For the displacement, `scroll-view.md` decision 2 already says that the whole pane
moves, scrollbar included, by one translation. A header that stayed while its pane moved would
tear away from the section it names. At the top of a list the first header's pinned place is its
natural place, so "travels" is also what an unpinned header does there, and the two cannot be told
apart. For the touch, a header that swallowed drags would be a dead strip exactly where a pull
starts, and a header that let taps through would activate a row the person cannot see. On stock
`GtkScrolledWindow` there is no displacement, and the gap is outside the scrolled window, so the
table holds there with its second and third row empty.

### 5. The edge

**Rule.** `PrielSidebarGesture` behaves the same on every platform and detects none. Its strip is
`AdwOverlaySplitView`'s own swipe area (`adwaita-vocabulary.md:168`). It claims as a tracker, at
the tracker threshold, a touch that started inside that area. It never widens the strip, never
moves it inward and never reads the platform.

| Platform | A quick swipe in from the edge | A finger that rests on the edge, then swipes | The toggle button |
|---|---|---|---|
| stock GNOME, Phosh | opens the sidebar on a root page (C12), goes back on a pushed page (C13) | the same | works |
| VibeOS | is the system's back (C1). The app's touch is cancelled before the tracker threshold, so the sidebar has not moved | is handed to the app after the compositor's rest time (C2), and then opens the sidebar or goes back as on GNOME | works |

The runtime signal is the cancel itself. The widget needs no other.

**Reason.** VibeOS offers no signal to read. Its session reports `XDG_CURRENT_DESKTOP=GNOME` and
owns no D-Bus name (finding 5), and a guess would break with the next change of the compositor. A
second strip just inside the system's would be invisible, could not be learned, and would be right
for one version of one compositor. It would also be a new value. Decision 0001 records that
Android and iOS split the same way, by where the finger lands, and VibeOS's rest time gives an app
the edge back in the one case where the person means it. Stock libadwaita already has the gesture
(finding 4), so "one widget, two platforms" is the stock behaviour and costs nothing.

### 6. Pointer and wheel are a separate map

**Rule.** A pointer input takes part only where a widget's spec turns it on. It is then arbitrated
as the touch it stands for, at the pointer's position, in the order of "Precedence". The map is
the next section.

A scroll can arm a refresh **only if the list was at its top when the scroll began**. A touchpad
scroll begins at `scroll-begin`. A wheel has no begin, so a wheel run begins with the first step
after a pause and ends, which is its release, at the next pause. A scroll that began on a scrolled
list never arms, however long it goes on at the top. Neither does the kinetic tail after the
fingers have left the touchpad.

**Reason.** It is the touch's own test. The refresh view asks `at_top` once, at `drag-begin`
(`src/priel-refresh-view.c:599-610`), and a touch that scrolled the list to its top never arms.
"Scrolls up to the top and stops" began on a scrolled list, so it is out, and arming takes two
motions: arrive, then pull. That is deliberate enough without a longer distance. The pause is not
a new value. It is the one libadwaita's carousel uses to end a wheel gesture
(`SCROLL_TIMEOUT_DURATION`, `adw-carousel.c`), which P63 measures into the vocabulary file and
cites.

### 7. Cancellation is a state

**Rule.** Two cases, told apart by whether the gesture had claimed.

| The gesture | When it loses the touch | What shows |
|---|---|---|
| had not claimed | another gesture claims, or the system cancels | **nothing.** No motion, no haptic, no activation, and no pressed row left behind (`press_cancel`, `src/priel-scroll-view.c:629-634`) |
| owned the touch and had moved content | the system cancels, the widget is disabled or unmapped, its action goes away | **the way back.** The content returns to where the gesture began, on the owner's own cancel row, with release velocity 0. It commits nothing, whatever distance it had reached, and fires no haptic and no announcement |
| owned the touch and had moved nothing | the same | nothing |

| Owner | Its cancel row |
|---|---|
| `PrielScrollView` | M4 of `scroll-view.md`, by `drag_cancel_cb` (`src/priel-scroll-view.c:898-910`). Velocity 0 at `:845`, no fling at `:860` |
| `PrielSwipeBin` | M12 of `swipe-bin.md` (`/swipe-bin-motion/m12-cancel`) |
| `PrielRefreshView` | M15 of `refresh-view.md` |
| `PrielViewPager`, `PrielSidebarGesture`, `PrielMediaViewer` | the row their spec names for it, back to the page, the state or the fit position the touch began with. The navigation spring and its clamp, no other driver |
| `PrielSelectionGesture`, extending drag | the rows selected so far stay selected. Selection is state, not motion, and each row already showed its check |
| the long-press family | before the time is up, nothing. After it, the menu or the mode stays. It no longer follows a finger |

**The cancel that must be visible** is the owner's. A gap that is open, a row that is offset, a
page half turned must travel back. A jump would look like a fault, and content left where the
finger dropped it is a broken state.

**The cancel that must not be visible** is the loser's. The case to check is the system's back
swipe on VibeOS (C1). The compositor recognizes it before any app threshold, so no row is offset,
no row looks pressed and no haptic fires. Anything the app showed would read as the app reacting
to a gesture that was never its own.

**Reason.** Every spec already has the row, so this adds no driver and no constant. The velocity
is 0 because a cancelled finger has no release. Nothing commits because the person did not lift.
Under reduced motion and with animations off, the two columns of each spec's motion table apply.

### 8. Haptics may not double

**Rule.** Only the owner fires, and only once its claim stands. At most one event per threshold
crossing per touch.

| Crossing | Event | Fired by | Never by |
|---|---|---|---|
| the long-press time | `long-press` | the member of the family that claimed, when its effect shows (`src/priel-context-bin.c:194`) | the members its claim cancelled, or any member on the timer alone |
| entering selection mode on a row, which also selects it | `long-press`, once | `PrielSelectionGesture` | no `selection` for that first row |
| the extending drag reaches a further row | `selection`, at most once per row, never within 100 ms of this touch's last haptic (amended 2026-11-28 by `selection-mode.md` decision 9, signed) | `PrielSelectionGesture` | |
| the arm distance, the first time in this touch | `armed` | the owner (`src/priel-swipe-bin.c:676`, `src/priel-refresh-view.c:411`) | a second crossing in the same touch |
| a committing release | `commit` | the owner (`src/priel-swipe-bin.c:750`, `src/priel-refresh-view.c:473`) | a cancel |
| a zoom limit, if P57 takes it | `limit`, once per touch and limit | `PrielMediaViewer` | |
| two thresholds of one owner on one event | the event of the state it ends in | the owner | the event it passed through |
| any of these by pointer, touchpad or key | none | | |
| the system's back on VibeOS | the system's own, if any | the compositor | the app, which was cancelled |

**Reason.** A haptic tells the hand which gesture has it. A tick from a gesture that then loses
says something false. Two `armed` at once cannot happen, because two owners cannot. The one real
collision is the long press, where three timers end together, and there the claim decides. The
rule can be checked by counting events per touch (`haptic_count`, `src/priel-swipe-bin.c:226`,
`src/priel-refresh-view.c:107`).

### 9. Accessibility

**Rule.** Every row of the claimant table names the loser's other path in its last column. A
gesture whose other path does not exist by construction is listed as a defect in "Accessibility"
below, with the phase that owes the fix.

**Reason.** The HIG rule in the brief. A gesture is a shortcut for a thing that can also be done
with a button, a menu item or a key.

### 10. What this document is not

See the section of that name.

## Pointer, wheel and touchpad

"As a touch" means the row of the claimant table for the same movement, with the same thresholds
and the same decision at release, and no haptic.

| Input | Scrolls | Arms a refresh | Pages | Swipes a row | Goes back | Moves the sidebar |
|---|---|---|---|---|---|---|
| Wheel, discrete steps | yes, by the stock path. Any step stops a fling and zeroes the displacement (`src/priel-scroll-view.c:936-944`) | yes, a run that began at the top (point 6) | only where nothing under the pointer scrolls along the wheel's axis, and only if P51 gives the pager a property for it, as `AdwCarousel:allow-scroll-wheel` | never | never | never |
| Two-finger scroll, mostly vertical | yes | yes, if it began at the top | never | never | never | never |
| Two-finger scroll, sideways by the tracker's own ratio (`adwaita-vocabulary.md` § "Swipe tracker") | a sideways scroller under the pointer first (C7) | never | as a touch | as a touch (`swipe-bin.md` § "The gesture") | as a touch, stock | never. The stock gesture is touch only and the scroll's swipe area is empty (`sidebar-gesture.md`, "Pointer, wheel and touchpad") |
| The kinetic tail of a touchpad scroll | yes | never | never | never | never | never |
| Primary-button drag, `allow-mouse-drag` FALSE, the default | never | never | never | never | never | never |
| Primary-button drag, `allow-mouse-drag` TRUE on that widget | as a touch (`src/priel-scroll-view.c:1676-1677`) | as a touch (`src/priel-refresh-view.c:1233`) | as a touch, if P51 gives the pager the property | as a touch (`src/priel-swipe-bin.c:1419`) | `AdwNavigationView`'s own setting | never: the split view's tracker is private and its `allow-mouse-drag` is FALSE, so there is no property to give (`sidebar-gesture.md`, finding 4) |
| Middle-button drag | never | never | never | never | never | never |
| Secondary click | no | no | no | no | no | no. It opens the context menu on the press (`context-bin.md` § "Input") |
| Primary button held still | nothing. The long-press family is touch only | | | | | |
| Pen | as a pointer, with its secondary button for the menu | | | | | |

| Input | Why it stands where it does |
|---|---|
| Wheel | It scrolls, and at the top of a list an upward step can scroll nothing, so arming takes nothing from scrolling. It never swipes or goes back, because swipe trackers read touchpad scrolling only and a wheel step has no sideways intent |
| Two-finger scroll | It has a begin and an end, so it can be arbitrated like a touch that starts at the pointer |
| Kinetic tail | The fingers have left. Nothing that happens after that is deliberate |
| Primary-button drag | With a pointer, a drag selects text, starts drag and drop or draws a rubber band, and the scrollbar and every button are in reach. The property is per widget, so in a mixed tree only the widgets that set it take part |
| Middle-button drag | No Priel gesture listens to that button. A middle click pastes the primary selection in text, and a drag that claimed the button would take that away |

## The 0001 clause

Decision 0001 adopted rule 2 on 2026-11-30 (P76): the row claims inside its bounds, and the
navigation view keeps a 32 px strip along the leading edge of itself (`edge_strip_px`, mirrored in
RTL), only on a page that can pop. The column "Rule 2" below is what the code does. The rule 1
and rule 3 columns stay as the record of what the alternatives would have meant. Four rows of
this file depend on the rule. Every other row reads the same under all four.

| # | Case | Rule 1 automatic (superseded) | Rule 1 explicit | Rule 2 (in force) | Rule 3 |
|---|---|---|---|---|---|
| R1 | a row of a pushed page, swiped towards the end, the row has a start action (C9, C13) | the back swipe claims anywhere on the row. The start action does not open for this touch | the same result if the app built the row without the start action, through C8's side without an action. If the app left it set, the row claims as the deeper tracker and the back swipe is lost on rows, which is the app's error under this rule | a touch that starts in the leading strip goes back. Any other touch is the row's | the row claims everywhere. The back swipe works only off rows |
| R2 | a root page, sidebar collapsed and closed, the touch starts inside the sidebar gesture's swipe area on a row with a start action (C12) | the sidebar gesture claims. The row's automatic check asks a second navigation gesture: it also leaves the start side alone for a touch that starts in that area | an app cannot build a row per touch position. The row keeps its action and claims as the deeper tracker, and the edge swipe opens the sidebar only off such rows | the sidebar gesture claims. The row leaves the leading strip, and on a root page the sidebar gesture is the navigation there | the row claims, as under rule 1 explicit |
| R3 | a root page without a sidebar, the touch starts in rule 2's leading strip on a row with a start action | the row claims | the row claims | nobody claims, or the pager if it has a page that way. The row leaves the strip whether or not navigation wants it (`demo/prototypes/arbitration.c:138`) | the row claims |
| R4 | a pager on a pushed page, a row with a start action swiped towards the end, the pager has a page that way (C10) | the pager claims. The row stays out because the page can pop, and the pager is the next tracker. The back swipe gets the touch only on the pager's first page (C11) | the same if the app left the start action off, else the row | from the leading strip the pager, elsewhere the row | the row |

On VibeOS a quick swipe that starts in the system strip is C1 under all four rules, which is what
decision 0001 means by "rule 2 holds whatever Priel does". R1 to R4 then describe a touch that
starts further in, or a finger that rested first.

Every vector that depends on one of these rows carries the row's number, so a change in P16
touches four rows here and the vectors that name them, and nothing else.

## The arbitration vectors

One row per case. A build phase lifts the rows that name its widget into a display test, and P65
builds the trees into the demo's arbitration scene.

How to read the trace column. A name in code type is a file in `bench/traces/`. Anything else is
written out and comes from `bench/gen-trace.py` (`segment` and `line`) on the 360x740 surface the
existing traces use. "A → B, 300 ms" is one segment. "Rest 700 ms" is repeated samples at one
point. "Tap" is a trace of one line. "Then" continues the same touch, and "second touch" starts
the next touch id. A command that starts with `--` is an option of `bench/inject`. All rows are
written for a left-to-right layout, and each tracker row is run a second time mirrored, with the
x coordinates reflected and the text direction set to right-to-left.

"Today" in the last column names a test that already asserts the row. A phase number names the
phase that lifts it.

### Scrolling

| # | Row | The tree under the finger | Trace | Owner | Also assert | Checked |
|---|---|---|---|---|---|---|
| V1 | C6 | `PrielScrollView` › list › `PrielSwipeBin` row | `vertical-scroll` | the scroll view | the row has not moved and is not activated | today, `/scroll-view/drag-scrolls`, `/swipe-bin/vertical-drag-scrolls` |
| V2 | C8 | the same, root page | `slow-drag` | the row | the list has not scrolled | today, `/swipe-bin/slow-drag-past-arm-commits`, `/scroll-view/sideways-is-not-the-views` |
| V3 | C8 | the same, list scrolled | `diagonal` | the row | the scroll view stepped out at the drag threshold | P65 |
| V4 | C6 | the same, list scrolled | (100,300) → (220,460), 400 ms | the scroll view | the row's offset is 0 for the whole touch | P65 |
| V5 | point 1 | the same, list scrolled | (100,300) → (260,460), 400 ms, an exact tie | the scroll view | as V4 | P65 |
| V6 | C5 | eligible `PrielRefreshView` › scroll view at the top › row | `pull-72px` | the refresh view | one request. The scroll view's displacement is 0 | today, `/refresh-view/pull-72-refreshes-once`, `/scroll-view/pull-at-top-arms-the-refresh` |
| V7 | C6 | the same, refresh view disabled | `pull-72px` | the scroll view | the band stretches, no request | today, `/scroll-view/pull-with-refresh-off-stretches-the-band` |
| V8 | C6 | the same, enabled, list scrolled down | `pull-72px` | the scroll view | no request | today, `/refresh-view/scrolled-list-is-not-pulled` |
| V9 | C5 | as V6, the row without a start action | `diagonal` | nobody | no request, gap 0 | today, `/refresh-view/diagonal-is-not-a-pull` |
| V10 | C3 | scroll view › list | `fling-wind-up` | the scroll view, at touch-down of the second touch | the second flick adds to the first | today, `/scroll-view/wind-up-adds` |
| V11 | C3 | scroll view › list of activatable rows | `fling`, then a second touch 150 ms after the lift, a tap at (180,400) | the scroll view | the list stops. No row is activated and none looks pressed | P65 |
| V12 | C3 | scroll view › list of `PrielContextBin` rows | `fling`, then a second touch 150 ms after the lift, rest 700 ms at (180,400) | the scroll view | no menu opens, no haptic | P65 |
| V13 | C3 | as V6, list scrolled a little | (180,300) → (180,500), 120 ms, then a second touch during the bounce at the top, (180,200) → (180,320), 400 ms | the scroll view | no request, gap 0 | P65 |
| V14 | C7 | vertical scroll view › row › horizontal scroll view | `slow-drag` on the strip | the inner scroll view | the outer one has not scrolled | P65 |
| V15 | C7 | pager › page › horizontal scroll view at the end of its range | (300,400) → (60,400), 600 ms | the inner scroll view | its band stretches. The pager has not moved | P52 |
| V16 | C6 | vertical scroll view › vertical scroll view | `vertical-scroll` on the inner one | the outer scroll view | finding 8 | P65 |
| V17 | C4 | scroll view with `overlay-scrolling` off | `--drag 354 300 354 500` | the scrollbar | the list scrolls although `allow-mouse-drag` is off | P65 |

### Trackers

| # | Row | The tree under the finger | Trace | Owner | Also assert | Checked |
|---|---|---|---|---|---|---|
| V18 | C8 | root page › list › row without a start action | `slow-drag` | nobody | nothing moves | today, `/swipe-bin/side-without-action-moves-nothing`, `/swipe-bin-motion/m14-openable` |
| V19 | C9, R1 | pushed page › list › row with a start action | `slow-drag` | the back swipe | the row's offset is 0. The page pops | today for the tracker, `/tracker-display/disabled-direction-pops`. P65 for the widget |
| V20 | C8 | the same, row with an end action | (300,400) → (60,400), 600 ms | the row | the page has not moved | P65 |
| V21 | C10 | pager on its second page › list › row without a start action | `slow-drag` | the pager | the row's offset is 0 | P52 |
| V22 | C8 | root page › pager on its second page › row with a start action | `slow-drag` | the row | the pager has not moved | P52 |
| V23 | C10, R4 | pushed page › pager on its second page › row with a start action | `slow-drag` | the pager | the row and the navigation view have not moved | P52 |
| V24 | C11 | pushed page › pager on its first page, off any row | `slow-drag` | the back swipe | the pager has not moved | P52 |
| V25 | C11 | root page without a sidebar › pager on its first page | `slow-drag` | nobody | the pager does not overshoot | P52 |
| V26 | C12, R2 | root page, sidebar collapsed and closed › row with a start action | (10,400) → (210,400), 300 ms | the sidebar gesture | the row's offset is 0 | P60 |
| V27 | C8 | the same | `slow-drag`, which starts outside the swipe area | the row | the sidebar stays closed | P60 |
| V28 | C13, R1 | pushed page, sidebar collapsed and closed › row with a start action | (10,400) → (210,400), 300 ms | the back swipe | the sidebar stays closed | P60 |
| V29 | C14 | sidebar open over the content | (250,400) → (40,400), 300 ms | the sidebar gesture | the sidebar closes | P60 |
| V30 | C14 | the same | tap at (340,400) | `AdwOverlaySplitView`'s click | the sidebar closes. The row under the dim layer is not activated | P60 |
| V31 | R3 | root page without a sidebar › row with a start action | (10,400) → (210,400), 300 ms | the row | on the headless compositor, which has no system strip | P65 |
| V32 | C8 | row, the finger rests in mid-swipe | `hesitation` | the row, from its first claim | no menu opens during the rest | P65 |

### Long press

| # | Row | The tree under the finger | Trace | Owner | Also assert | Checked |
|---|---|---|---|---|---|---|
| V33 | C16 | scroll view › `PrielContextBin` › activatable row | rest 700 ms at (180,400), lift | the context bin | the menu is open. The row is not activated. One `long-press` | today, `/context-bin/release-activates-nothing` |
| V34 | C16 | the same | (180,400) → (184,404), 700 ms | the context bin | movement inside the drag threshold does not cancel | P65 |
| V35 | C6 | the same | rest 300 ms at (180,500), then → (180,300), 400 ms | the scroll view | no menu, no haptic | today, `/context-bin/scroll-opens-nothing` |
| V36 | C16 | scroll view › context bin › `PrielSwipeBin` row | rest 700 ms at (60,400), then → (300,400), 600 ms | the context bin | the row's offset is 0. The list has not scrolled | P65 |
| V37 | C15 | context bin › row › control with `EbbLongPress` | rest 700 ms on the control | `EbbLongPress` | no menu. One `long-press`, not two. The control's click does not fire | P61 |
| V38 | C16 | the same | rest 700 ms on the row beside the control | the context bin | the control's second action has not fired | P61 |
| V39 | C17 | selection list, rows without a context bin | rest 700 ms at (180,400), lift | the selection gesture | the mode is on with that row selected. One `long-press`, no `selection` | P54 |
| V40 | C18 | the same | rest 700 ms at (180,300), then → (180,500), 600 ms | the selection gesture | the list has not scrolled. Every row passed is selected, one `selection` each | P54 |
| V41 | C19 | the same, mode already on | `vertical-scroll` | the scroll view | the selection has not changed | P54 |
| V42 | C16 | selection list, rows inside a context bin | rest 700 ms at (180,400), lift | the context bin | the menu is open. The mode is off | P54 |

### Text, header and viewer

| # | Row | The tree under the finger | Trace | Owner | Also assert | Checked |
|---|---|---|---|---|---|---|
| V43 | C20 | scroll view › bubble with a selectable label under `EbbTextGuard` | `vertical-scroll`, starting on the text | the scroll view | no selection | P62 |
| V44 | C20 | the same, the bubble inside a context bin | rest 700 ms on the text | the context bin | the menu offers "Select all" and "Copy" | P62 |
| V45 | C20 | the same | two taps on one word, 150 ms apart | nobody | no selection | P62 |
| V46 | C20 | the same | `--drag 100 400 250 400` | the label | the text between is selected, as without a guard | P62 |
| V47 | C21 | scroll view › list with a pinned header, scrolled | (180,100) → (180,400), 400 ms, starting on the header | the scroll view | the list scrolls. No request | P56 |
| V48 | C21 | eligible refresh view › the same, at the top | `pull-72px`, shifted to start on the header | the refresh view | the header's distance to the first row stays 0 | P56 |
| V49 | C21 | as V47 | tap on the header | nobody, or the header's own control | the row under the header is not activated | P56 |
| V50 | C22 | `PrielMediaViewer`, fit size, a next picture exists | (300,400) → (60,400), 600 ms | paging | the picture has not moved down | P58 |
| V51 | C23 | the same | (180,300) → (180,540), 400 ms | dismiss | the picture has not moved sideways | P58 |
| V52 | point 1 | the same | `vertical-scroll` | nobody | nothing moves | P58 |
| V53 | point 1 | the same | (100,300) → (260,460), 400 ms, an exact tie | dismiss | | P58 |
| V54 | C24 | the same, zoomed in | `slow-drag` | the pan | the page has not changed | P58 |
| V55 | C25 | the same, fit size | two touches at (140,400) and (220,400), moved apart to (80,400) and (280,400), 300 ms | the pinch | no paging, no dismiss | P58 |

### Cancel and haptics

The bench cannot inject a cancel (finding 3). These rows reach one from inside the app, which is
the same handler.

| # | Row | The tree under the finger | Trace | Owner | Also assert | Checked |
|---|---|---|---|---|---|---|
| V56 | point 7, loser | as V6, the pull starts on an activatable row | `pull-72px` | the refresh view | from the claim on, the row does not look pressed, and it is not activated at the lift | P65 |
| V57 | point 7, owner | scroll view › `PrielSwipeBin` row | (60,400) → (200,400), 300 ms, then rest 1000 ms. The test makes the row insensitive at 600 ms | the row, until the cancel | the row returns to offset 0 on M12. No commit, no haptic | today, `/swipe-bin-motion/m12-cancel` |
| V58 | point 7, owner | as V7 | (180,200) → (180,300), 300 ms, then rest 1000 ms. The test makes the scroll view insensitive at 600 ms | the scroll view, until the cancel | the band returns on M4, no fling | P65 |
| V59 | point 7, owner | as V6 | the trace of V58, with the refresh view made insensitive | the refresh view, until the cancel | the gap returns to 0 on M15. No request | today, `/refresh-view-motion/m15-cancel` |
| V60 | point 8 | as V6, on a `PrielSwipeBin` row | `pull-72px` | the refresh view | one `armed` and one `commit`, both the refresh view's. None from the row | P65 |
| V61 | point 8 | scroll view › `PrielSwipeBin` row | (60,400) → (260,400), 400 ms, then → (100,400), 300 ms, then → (260,400), 300 ms | the row | one `armed` for the touch | P65 |

### Pointer and keys

| # | Row | The tree under the pointer | Input | Owner | Also assert | Checked |
|---|---|---|---|---|---|---|
| V62 | point 6 | pager › scroll view, scrolled to the top › `PrielSwipeBin` row | `--scroll 180 400` | the scroll view | the list scrolls. No page change, no row offset | P63 |
| V63 | point 6 | scroll view › list | `fling`, then `--scroll 180 400` | the scroll view | the fling stops with the first step | P65 |
| V64 | point 6 | scroll view › `PrielSwipeBin` row, `allow-mouse-drag` off everywhere | `--drag 60 400 300 400` | nobody | nothing moves | today, `/mouse-drag/property` |
| V65 | point 6 | the same, `allow-mouse-drag` on for the row only | `--drag 60 400 300 400` | the row | as V2, without a haptic | today, `/mouse-drag/property` |
| V66 | point 6 | the same | `--drag 180 600 180 300` | nobody | the list has not scrolled, because the scroll view's own property is off | P65 |
| V67 | point 6 | as V6, `allow-mouse-drag` on for the refresh view | `--drag 180 200 180 300` | the refresh view | one request, no haptic | P63 |
| V68 | C16 | as V33 | `--click 273 180 400` | the context bin | the menu opens on the press | today, `/context-bin/inputs` |
| V69 | C9 | pushed page, a context menu open | `--keys 0xffe9+0xff51`, which is Alt+Left | the context bin | the menu closes and the page stays. A second chord pops the page | today, `/context-bin/back/alt-left` |

## Accessibility

The last column of the claimant table names the other path for each row. This table says where
that path comes from, because a path the app may forget is not a path.

| Gesture | Its other path | Exists by construction |
|---|---|---|
| scrolling | keys, the scrollbar, the wheel | yes, stock |
| pull to refresh | the app's refresh action | no. `refresh-view.md` § "Accessibility" requires it of the app |
| row swipe | `menu-model`, `swipe.start` and `swipe.end` | the two accessible actions yes, the menu when the app sets it (`swipe-bin.md` § "Accessibility") |
| paging | the switcher and the keys | P51 point 3 requires both |
| back swipe | the Back button, Alt+Left, the Back key | yes, stock |
| sidebar swipe | a toggle button | no, defect D4 |
| context menu | secondary click, the Menu key, Shift+F10, `menu.popup` | yes (`context-bin.md` § "Input") |
| entering selection mode | a header-bar button | P53 owes it |
| the extending drag | a tap per row, Shift+click, Shift+arrow | P53 owes them |
| the second action of `EbbLongPress` | a menu item or a key | no, defect D1 |
| selecting text by touch | "Select all" and "Copy" in a menu | no, defect D2 |
| the viewer's paging and dismiss | buttons, arrow keys, Escape, Back | P57 point 11 requires a key for each |
| the viewer's pinch | a double tap, keys | by key yes (P57), by pointer no, defect D3 |

Defects, each with the phase that owes the fix.

| # | Defect | Owed by |
|---|---|---|
| D1 | `EbbLongPress` is a behaviour and cannot add a menu item. An app can ship a second action that nothing but a resting finger reaches. The helper must fire something a menu item and a key can fire as well, and its documentation must say that the app owes both | P61 |
| D2 | Under the guard a touch cannot select part of a text, and a selectable `GtkLabel` opens no menu on a long press by itself. Without a `PrielContextBin` around the bubble a touch cannot copy at all. The guard's documentation must require the bin with "Select all" and "Copy", and the demo must show it | P62 |
| D3 | A pointer has no pinch. P57 names keys for zooming and no pointer path. It needs visible zoom buttons or Ctrl with the wheel, whichever libadwaita's own viewers use | P57 |
| D4 | `AdwOverlaySplitView` brings no toggle button. On VibeOS a quick swipe from the edge is the system's (C1), so the button is the only quick path there. The gesture's documentation must require it | P59 |

A screen reader user reaches every owner's action through the paths above. No rule in this file
depends on seeing the content move.

## What this document is not

- **No look.** It draws nothing and names no colour, radius or duration.
- **No value.** Every distance and time is a setting or a number in a widget's own spec. Where
  this file needs one, it cites the place. The numbers in the vector table are trace coordinates
  and belong to the bench.
- **No API.** It adds no property, signal or function. Where a rule needs a widget to know
  something, the widget finds it out the way `back_swipe_claims` does, from the tree.
- **No spec for the widgets P51 to P63 write.** It says who gets the touch. What the owner then
  shows is that widget's spec.
- **No change to decision 0001.** "The 0001 clause" says what follows from each of its rules. P16
  decides between them.
- **No rule for a second finger on a widget that already owns a touch.** Each spec has its own
  rows for that (`swipe-bin.md` M10 and M11, `refresh-view.md` M12 and M13). The one case with two
  fingers that this file rules is the pinch (C25).
- **No rule for drag and drop.** No Priel widget starts a drag today. The first one that does
  brings its row to this file.

## Follow-ups for other phases

| Phase | What it takes from here |
|---|---|
| P16, P66 | "The 0001 clause". A change of rule touches R1 to R4 and the vectors that name them. The device review runs C1 and C2, which no bench trace reaches |
| P51, P52 | The pager is a tracker in the bubble phase. It can act only in a direction that has a page and does not overshoot at its ends (point 2). It never revises a claim (point 1). The documentation says that a row with actions on both sides cannot be paged by a drag on it. The wheel pages only behind a property (point 6). Vectors V15, V21 to V25 |
| P53, P54 | The selection gesture is the outermost member of the long-press family (point 3). The extending drag needs no arbitration of its own, because the touch is already owned (C18). Haptics as point 8. The documentation shows the "Select" menu item for rows inside a context bin. Vectors V39 to V42 |
| P55, P56 | The header is a descendant of the scroll view and travels with the pane (point 4, finding 6). Vectors V47 to V49 |
| P57, P58 | Paging and dismiss are two trackers on one diagonal, the dismiss only downward. A zoomed picture belongs to the scrolling family. The pinch claims when the second finger lands before any claim. Defect D3. Vectors V50 to V55 |
| P59, P60 | Finding 4 changes the brief's premise. No platform detection and no strip of its own (point 5). The row's automatic check learns the sidebar gesture (R2, finding 7), in `src/priel-swipe-bin.c` with a test and one sentence in `swipe-bin.md`. Defect D4. Vectors V26 to V30 |
| P61 | The order of the three long presses and the one haptic (points 3 and 8). Defect D1. Vectors V37 and V38 |
| P62 | The guard never claims. A touch selects through the menu, not by a long press and not by a double tap. Pointer and keys stay as stock. Defect D2. Vectors V43 to V46 |
| P63 | The scroll that may arm a refresh (point 6) and the pointer map. It measures the carousel's pause into `adwaita-vocabulary.md` and cites it. It extends `bench/inject` by the inputs of finding 3. Vectors V62 and V67 |
| P64, P65 | The vector table is the arbitration scene's list of cases. The trees it needs are in its third column |

## Findings

1. **Stock `GtkScrolledWindow` draws the sideways boundary elsewhere.** A view that scrolls on one
   axis steps out only when the travel across is more than twice the travel along
   (`gtkgesturepan.c:142`, `:191`). In between it claims at the drag threshold
   (`gtkscrolledwindow.c:991-997`). On a stock list a row swipe therefore needs a flatter drag
   than on `PrielScrollView`, and V3 ends with the scroll view as owner. A view that scrolls both
   ways has no pan gesture and claims every drag. The rule of this file holds on both, since each
   gesture decides by its own test. Point 1's diagonal is what Priel's gestures do, checkable
   today at `src/priel-scroll-view.c:816-825`. Nothing in `scroll-view.md` needs to change.
2. **Stock `GtkScrolledWindow` stops a fling at touch-down without claiming.**
   `scrolled_window_drag_begin_cb` cancels the deceleration and leaves the touch pending
   (`gtkscrolledwindow.c:939-957`). The list stops, and the same touch can still activate the row
   or open its menu. C3, V11 and V12 hold on `PrielScrollView` only
   (`src/priel-scroll-view.c:784-790`). On a stock list the rest of the procedure applies
   unchanged from step 2.
3. **`bench/inject` cannot produce four inputs this file rules.** Each is listed with what waits
   for it. None of them is a row of the vector table.

   | Missing input | What waits for it | Until then |
   |---|---|---|
   | a touch cancel from the compositor | C1 and C2, and the system cancel of point 7 | V57 to V59 reach the same handlers from inside the app. The device review in P66 runs the real one |
   | an upward wheel step. `--scroll` sends three steps down | the wheel that arms a refresh (point 6) | P63 adds a direction to `--scroll` |
   | a smooth two-finger scroll outside `--self-test` | every touchpad row of the pointer map | P63 adds it as an option |
   | a drag with another button than the primary | the middle-button row of the pointer map | P63 adds a button to `--drag` |
4. **libadwaita already has the sidebar gesture.** `AdwOverlaySplitView` has
   `enable-show-gesture` and `enable-hide-gesture`, both on by default, since 1.4. The P59 brief
   assumes that no gesture exists. P59 measures the stock gesture first and specifies only what it
   lacks.
5. **VibeOS gives an app nothing to detect it by.** Its session reports
   `XDG_CURRENT_DESKTOP=GNOME`, and no D-Bus name of its own was found. Point 5 is written so that
   no detection is needed. VibeOS's own Files app shows the cost of the other way. Its drawer
   listens on a strip that lies wholly inside the system's (VibeOS, `apps/files/src/fm-drawer.c`),
   so a quick swipe never reaches it.
6. **A pinned header outside the scrolled window breaks the pull.** The refresh view decides "at
   the top" by walking from the picked widget up to itself and asking every `GtkScrolledWindow` on
   the way (`src/priel-refresh-view.c:218-233`). A header laid over the scroll view as a sibling
   is picked first, and the walk passes no scrolled window. A pull that starts on the header of a
   scrolled list would then arm a refresh, and a drag on it would not scroll. Point 4 therefore
   requires the header to be a descendant. Checkable from P56 on, with V47.
7. **The row's check knows one navigation gesture.** Under rule 1 `back_swipe_claims` asked the
   navigation view and nothing else; under rule 2 `in_back_strip` does the same for the
   navigation view's strip (`src/priel-swipe-bin.c`). Row R2 needs it to ask the
   sidebar gesture as well. Until P60 does that, a row with a start action claims an edge swipe on
   a root page, which is what rule 1 explicit and rule 3 give, and what rule 2 gives too: its strip
   only exists on a page that can pop (`in_back_strip`, `src/priel-swipe-bin.c`), so the row's
   check no longer asks the navigation view for the whole row.
8. **Two scroll views on one axis leave the inner one without touch.** `scroll-view.md` rules that
   the outer one claims, and a scroll view asks whether the axis has range, not whether distance
   is left. The inner view never scrolls by touch while the outer one has range. Stock GTK does
   the same. This file does not change the rule. An app must not nest two scroll views on one
   axis, and the `PrielScrollView` documentation should say so.
9. **Decision 0001's "Notes per rule" are four empty headings.** The thumb test moved to P16, and
   its notes are what R1 to R4 will be checked against.
10. **The system strip and rule 2's strip are almost the same strip.** The compositor's is 90
    device pixels wide (`EDGE_W`, VibeOS `extension/back.js`), 30 px at the 6T's scale, and rule
    2's is the swipe border.
    Under rule 2 on VibeOS the leading strip would belong to the system nearly everywhere, so
    rules 1 and 2 differ on that device only for a finger that rests first.

## Decisions for sign-off

The rulings of this file, for Pascal to confirm or change. The first eleven follow from the code
and the specs as they are. The last five are choices, each with the recommendation this file was
written under.

1. One touch has one owner, the first gesture that claims it. A gesture claims only what it can
   act on, and it decides once.
2. Kind ranks before depth. The order is the system strip, a claim at touch-down, the refresh
   view, the scroll views from the outside in, the trackers from the inside out, the long-press
   family from the inside out, the click.
3. The axis lock is the diagonal at the gesture's own threshold, a tie is vertical, and no claim
   is revised when the finger turns.
4. The pinned header travels with the refresh gap and with the displaced pane, scrolls and pulls
   like the list under it, and never lets a touch through to a hidden row.
5. `PrielSidebarGesture` behaves the same on every platform and detects none. On VibeOS the quick
   edge swipe is the system's back, and a rested finger opens the sidebar.
6. A scroll arms a refresh only if the list was at its top when the scroll began. The kinetic tail
   never arms.
7. A gesture that never claimed shows nothing when it loses. An owner that is cancelled returns
   its content on its own cancel row, with velocity 0, and commits nothing.
8. Only the owner fires a haptic, at most one per threshold crossing per touch.
9. A pointer takes part only where a widget's property turns it on. The wheel never swipes, pages
   only behind a property, and a middle-button drag does nothing.
10. `scroll-view.md` stays as it is. `swipe-bin.md` gains one sentence in P60 (decision 12).
11. Defects D1 to D4 go to P61, P62, P57 and P59.
12. **The pager against a row.** The row wins wherever it has an action on that side, and the
    pager gets every other sideways drag. Recommended, because it needs no new value and matches
    what the bubble phase does. The alternative is an app-set switch that lets the pager win on
    rows, which is a new property and belongs to P51 if Pascal wants it.
13. **The three long presses.** Innermost first, so the menu outranks selection mode on a row
    that has both, and the menu carries a "Select" item. Recommended, because it is GNOME's
    reading and a wrong menu costs one tap. The alternative is Android's reading, selection
    first, which leaves the menu without a touch path.
14. **Text under the guard** is selected through "Select all" and "Copy" in the row's menu, not
    by a long press and not by a double tap. Recommended, because the long press is taken
    (decision 13) and a selectable label claims a touch on the press, which is the fault the
    guard exists to remove. The cost is that a touch cannot select part of a text.
15. **Row R2.** Signed under rule 1 automatic, where the row also yields its start side to the
    sidebar gesture, for a touch that starts inside the gesture's swipe area. Recommended then,
    because rule 1 says that navigation outranks row actions and the sidebar is navigation. Under
    rule 2, which is in force, the strip exists only on a page that can pop, so on a root page the
    row keeps its start side everywhere; the sidebar gesture's area is a second strip (answered by P59 and built in P60,
    `sidebar-gesture.md`, "The second strip, exactly"): the row leaves the side that points at a
    collapsed, closed sidebar to a touch that starts in the split view's swipe area, and keeps
    everything else. The alternative leaves the edge swipe to the row and opens the sidebar only
    off rows with a start action.
16. **The pager's ends.** The pager does not overshoot at its first and last page. Recommended,
    because an overshoot would claim a drag that the back swipe can act on, and an overshoot that
    depended on the tree above would make one pager behave in two ways. The alternative, as
    `AdwCarousel` does, costs the back swipe on a pager's first page.

Signed off: 2026-11-27 Pascal, in chat: "P50 unterschrieben, alles wie empfohlen" (decisions 12 to 16 as recommended)
