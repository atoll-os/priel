# `PrielPinnedHeader`, specified

The spec for a section header that stays at the top of a list while the rows of its section pass
under it, and that the next section's header pushes out. P56 builds the block from it and chooses
nothing: no mechanism, no pixel, no rule of the stylesheet. A gap here means stop and report.

Written 2026-11-28 by `paid-opus` with Fable (plan phase P55). Values come from
[adwaita-vocabulary.md](adwaita-vocabulary.md), § "Section headers (read for P55)". What the header
does at the top of a list and under a finger comes from
[touch-arbitration.md](touch-arbitration.md) (P50, signed 2026-11-27), which this file cites and
does not restate. Numbers marked *measured* come from `tests/reftests/pinned-header/probe.py`, a
prototype of the mechanism on stock widgets, and from the references below, run under
`dev/headless-run` at 360 px wide on 2026-11-28 with libadwaita 1.10.0 and GTK 4.24.1. Source lines
are libadwaita `42f647ff`, GTK `d706775788` (4.23.2-118) and the HIG at `97028ea`. Priel lines are
`4070090`. No widget exists yet, so nothing here was measured on one.

## The block in one paragraph

`PrielPinnedHeader` is a wrapper around the app's `GtkListView`. It sits between the list and its
scrolled window, so it scrolls, pulls and travels with the pane exactly as the list does. When the
header of the section at the top edge has scrolled out, the wrapper shows a copy of it at the top
edge, built by the list's own header factory, and cuts the list off under it. Nothing new is
drawn: the copy is the list's header, the line under it is the stock undershoot. The app keeps its
model and its header factory and adds one widget. The position can be had from public API, so
this is a go, at a price that findings 1 to 4 name.

## What the block is

| Option | What it cannot reach | Verdict |
|---|---|---|
| The list's own header, held in place | the list hides a child that is more than 10 px outside the view and does not allocate it (`gtklistbase.c:48`, `:1549-1550`). *Measured:* 60 px into a section its header is not child-visible and not mapped. A widget that is not allocated draws nothing, and its parent is the list, so nobody else may allocate it | impossible |
| A `GtkWidgetPaintable` of the list's header, drawn at the top | the paintable is empty while the widget is not drawable (`gtkwidgetpaintable.c:278-284`), which is the whole time the header is pinned. While it is drawable its image is taken after the paint (`:372`), one frame late | impossible |
| An overlay above the scrolled window that reads the adjustment and the model | the adjustment says how far the list has scrolled and the model says where sections start in items. Nothing public turns one into the other for rows of unequal height. It is also a sibling of the scrolled window, which P50 forbids: [touch-arbitration.md](touch-arbitration.md), point 4 and finding 6 | rejected twice |
| A header widget of the app's, outside the list, with a title the app sets | the app writes every header twice, and a header with a control needs its handlers twice. Retirement would delete app code and not only a wrapper | rejected |
| Running the list's header factory in Priel | `gtk_list_item_factory_setup` and `gtk_list_header_new` are private (`gtklistitemfactoryprivate.h:60`, `gtklistheaderprivate.h:42`), and so is the factory's class (`gtklistitemfactoryprivate.h:33`) | no public symbol |
| **A wrapper that is the list's parent, with a second stock `GtkListView` as the copy** | start of a section in items for the copy's own `GtkListHeader`, finding 2. A header factory without signals, finding 4 | **chosen** |

**Reason.** The wrapper is the only place that sees both things the block needs. As the list's
parent it allocates the list first and reads the finished layout in the same pass, so the header
is never a frame late. As a descendant of the scrolled window it satisfies P50 without a rule of
its own. `AdwClampScrollable` is the stock precedent for a `GtkScrollable` that hands its
adjustments to a child (`adw-clamp-scrollable.c:72`, `:441-453`). A stock list view is the only
public thing that runs a `GtkListItemFactory`, so the copy is one.

## Where the position comes from

All of it happens in the wrapper's `size_allocate`. A change of the vertical adjustment's value
queues one (`gtk_widget_queue_allocate`, `gtkwidget.h:292`), and so does everything that resizes
the list.

1. Allocate the list at the wrapper's whole size (`gtk_widget_allocate`, `gtkwidget.h:301`). The
   list now has this frame's layout.
2. Walk the list's children from `gtk_widget_get_first_child` (`gtkwidget.h:888`) with
   `gtk_widget_get_next_sibling` (`:892`) to the first child `t` that is child-visible
   (`gtk_widget_get_child_visible`, `:472`) and whose lower edge, from `gtk_widget_compute_bounds`
   (`:489`) against the wrapper, is below 0.
3. From `t`, itself included, walk back with `gtk_widget_get_prev_sibling` (`:894`) to the first
   child `h` that is a header. A child is a header when it is the parent of the child of a live
   `GtkListHeader` (`gtk_list_header_get_child`, `gtklistheader.h:47`). "Live" is below. No `h`:
   nothing is pinned.
4. `h` is child-visible and its upper edge is at 0 or below it: nothing is pinned. The list shows
   that header itself. A header taller than the copy's (a first header that carries a large title
   its factory leaves out of the copy) keeps showing itself until the difference has scrolled
   out, so the copy takes over exactly where the heading line sits (P83).
5. Otherwise the pinned section is the one of `h`. Its `GtkListHeader` gives the first item
   (`gtk_list_header_get_item`), and the section model gives `start` and `end` for where that item is.
   The header's own `start` and `end` are only where the search begins: *measured* in plain GTK 4.24.2, one
   row inserted at the top leaves them behind in every header that is shown already, while the item is
   right (#44). The search goes outwards from where the last one ended, so it nearly always hits at once.
6. `n` is the next sibling after `h` that is a header. If `n` exists and is child-visible, the
   copy's offset is `y = MIN (0, top (n) − H)`, else `y = 0`. `H` is the copy's height, below.
7. The strip is `H + y` px high. A strip of 0 pins nothing.

**The start stays the start.** A list view at its start anchors on its first row. *Measured:* its
first allocation puts that row's upper edge at 0 and so hides the first header, and a change of its
size lets it drift a part of that way (14 px when it loses 48 px of height). The wrapper undoes
both. It does not undo a scroll to the focus or to a row the app asked for.

**Live headers.** The wrapper connects to `bind` and `unbind` of the list's header factory
(`gtksignallistitemfactory.c:188`, `:218`) and keeps the set of bound `GtkListHeader` objects.
The copy runs the same factory, so its header is in the set too. It is no child of the list and
the walk never meets it. When the wrapper gets a child, and when the child's `header-factory`
notifies, it connects and then sets the list's header factory to `NULL` and back
(`gtk_list_view_set_header_factory`, `gtklistview.h:61`), ignoring the two notifications it
causes. The list hands a new factory to every header widget it has (`gtklistview.c:1178-1203`), so
headers bound before the wrapper listened are bound again. *Measured:* a list that was on screen
for half a second and was then wrapped pinned in its first frame, because a list that changes its
parent binds its headers anew. A factory changed under a wrapper that is on screen was not
measured, and P56's test asserts it.

**Why the header of a long section is there to be found.** For every range of rows the list
tracks, it creates the header widget of that range's section (`gtk_list_item_manager_ensure_items`,
`gtklistitemmanager.c:1283`, the header at `:1314-1339`). The rows on screen are always tracked.
So the header of the section at the top edge exists as a widget, bound and not allocated, however
far above it lies. *Measured* in a section of 400 rows, 10 000 px in: found, `start 18`,
`end 418`. This is how the list is built and no header says it. Finding 3.

**Which header, on a fling.** *Measured:* 80 frames, among them twelve of 937 px, twenty of
−413 px, forty of 7 px and jumps of 20 000 px across sections of 1 to 400 rows. In every frame the
painted header and its offset were the ones the finished layout asks for, read back after the
paint: 0 late, 0 with the wrong label. The list recycles its rows in step 1, before the walk, so
the walk never meets a row that is about to go.

**When the wrapper allocates.** It queues an allocation of itself on `value-changed` and `changed`
of the vertical adjustment (`gtkadjustment.c:234`, `:219`), on `items-changed` and
`sections-changed` (`gtksectionmodel.c:82`) of the list's model (`gtk_list_view_get_model`,
`gtklistview.h:49`), and on a notification of the list's `model`, `header-factory` or
`css-classes`. It has no tick callback, no timer and no idle. Everything it does, it does inside
an allocation.

**Fail closed.** The wrapper pins nothing, and says so once with `g_warning`, when the list's
model is not a `GtkSectionModel`, when the list has no header factory, when that factory is not a
`GtkSignalListItemFactory`, when the list is horizontal (`gtk_orientable_get_orientation`,
`gtkorientable.h:53`), or when a bound header's child is a grandchild neither of the list nor of
the copy. It pins nothing and says nothing while the header is too tall, see "The copy", and
while the list is wider than the wrapper, which is when the horizontal adjustment's `upper` is
above its `page-size`. In each case the list behaves as it does without the wrapper.

## The copy

| Decision | Value | Reason |
|---|---|---|
| What it is | a second `GtkListView`, child of the wrapper, with the list's header factory and no row factory | The only public way to run the factory. The header it builds is the app's, with the app's handlers |
| Its model | `gtk_no_selection_new` (`gtknoselection.h:32`) over a `GtkSliceListModel` (`gtkslicelistmodel.h:39`) of the list's model, `offset = start`, `size = end − start`, set when the pinned section changes (`:49`, `:54`) | A slice is a `GtkSectionModel` (`gtkslicelistmodel.c:176`), so the copy has exactly one section and one header. The whole section, so that the header's `item` and `n-items` are the list's. Finding 1 is the price, finding 2 the remainder |
| Its style classes | those of the list (`gtk_widget_get_css_classes`, `gtkwidget.h:931`), kept in step on `notify::css-classes`, and `pinned` | The stock rules `listview > header` and `.rich-list > header` then give the copy the list's padding and weight. *Measured:* a header under a `listview` node with the same classes has the box and the colour of the list's, 42 px high |
| Its height `H` | the natural height of its header for the wrapper's width (`gtk_widget_measure`, `gtkwidget.h:310`) | The header grows with the text. *Measured:* 42 px at 100 %, 60 px at 200 % |
| Its place | allocated `width × H` with a translation of `y` px | Whole pixels: the list allocates its children on whole pixels and `H` is one |
| Its own scrolling | after allocating it, if its vertical adjustment (`gtk_scrollable_get_vadjustment`, `gtkscrollable.h:56`) is not 0, set it to 0 (`gtkadjustment.h:84`) and allocate it once more | A list view anchors on a row, which puts its header out of view. *Measured:* without this the copy's header was off its place in 80 of 80 allocations, with it in 0, at 1 to 3 second allocations in 80 frames |
| Too tall | when `H` is more than half the wrapper's height, nothing is pinned | At least half of the view stays list. The block's own number, decision 6 |
| Focus | `gtk_widget_set_can_focus (copy, FALSE)` (`gtkwidget.h:377`) | See "Accessibility" |
| Its rows | it has no row factory, so its rows are empty. They lie below its header and outside its `H` px, and a list clips itself (`gtklistbase.c:2072`) | *Measured:* 13 children after a change of section |
| Touch | the copy can be targeted | P50, C21: a tap on the header reaches the header's control or nobody, never the row under it. *Measured:* a pick at (180, 10) returns the copy's header |

## It is not a new surface

The wrapper snapshots the list inside `gtk_snapshot_push_clip` (`gtksnapshot.h:96`) with the
rectangle below the strip, then the copy, then the cue (`gtk_widget_snapshot_child`,
`gtkwidget.h:914`). The rows under the header are not covered. They are not drawn.

| Decision | Value | Reason |
|---|---|---|
| Behind the header | nothing of the block's. The copy paints what its `listview` node paints with the list's classes, and behind that is whatever is behind the list | A plain list paints `--view-bg-color` (`_lists.scss:5-8`) and so does the copy. A `.navigation-sidebar` list paints nothing (`_sidebars.scss:113-116`) and neither does the copy, so the pane shows through both. A cover would need a colour, and `--card-bg-color` is not opaque in dark |
| The copy's box | no padding, margin, border, radius or shadow of its own | `.navigation-sidebar` puts 6 px above and 4 px below its list (`_sidebars.scss:149-150`). On the copy that would move the header 6 px at the moment it is pinned |
| Separation cue | the stock undershoot: a 1 px line and a 4 px gradient of `--shade-color` at 75 %, directly under the strip, for as long as a header is pinned | The declarations of `@mixin undershoot (top)` (`_drawing.scss:61-70`), which a scrolled window draws at its upper edge when content has passed it (`gtkscrolledwindow.c:2104-2110`). Rows are cut at the header's lower edge in the middle of a glyph, and without an edge that reads as a fault |
| Who draws the cue | the wrapper, on a node of its own with the stock declarations | The stock node is drawn at the scrolled window's inner edge. `GtkScrollable.get_border` would move that edge under the header (`gtkscrolledwindow.c:2901-2917`), as `GtkColumnView` does (`gtkcolumnview.c:279-291`), but the scrollbar is placed from the same border only when the scrolled window is allocated (`:3238`), and the strip changes without that. The wrapper therefore reports no border |
| Sidebar | nothing extra | `.sidebar-pane` sets `--shade-color` to `--sidebar-shade-color` (`_sidebars.scss:10`), and the cue inherits it |
| Elevation, colour | none | Brief |

The references `plain`, `sidebar` and `boxed-middle` show the three backgrounds.

## The handover

The incoming header pushes the outgoing one up and takes its place.

| Decision | Value | Reason |
|---|---|---|
| Kind | a push, 1:1 with the content | It is no animation. The incoming header is the list's own and moves with the finger, and the copy moves by the same pixels. A crossfade runs on a clock while the finger holds the list, and a swap covers the incoming header's text for `H` px and then changes it under the eye. The HIG has no page on section headers. Its principle is not to distract (`principles.rst:45`), and a header that does anything the finger did not ask for distracts |
| The push starts | when the incoming header's upper edge is `H − 1` px below the top edge. The copy is then at `y = −1` | At `H` the two touch and nothing has moved |
| The swap completes | when the incoming header's upper edge is at 0. The copy is at `y = −H`, the strip is 0, nothing is pinned, and the list shows the header itself | Step 4 above |
| One pixel further | the incoming header is the pinned one, at `y = 0` | Its own widget is 1 px out and the copy covers it |
| The cue | stays on the strip's lower edge and leaves with it | It marks where rows are cut. During the push that is the outgoing header's lower edge, which is also the incoming one's upper edge |
| Headers of unequal height | `H` is the outgoing copy's height for the whole push | The copy is the one that moves |
| Going back | the same positions in reverse. The outgoing section's copy comes down from `y = −H` | One rule, read from the layout |

## States

`tests/reftests/pinned-header/gen-ref.py` writes one reference per row, from stock widgets only:
boxes with the CSS names `listview`, `header` and `row`, so that the stock rules apply unchanged,
and a stock `undershoot-top` for the cue. P56 renders each at 360 × 294 and compares, in light,
dark, `hc`, `hc-dark` and RTL. The gate of the P55 brief renders them at the default size of
`tests/render`, 320 × 120 (`tests/render.c:15`), which shows that they load and nothing more. The
sizes in this file are those of 360 × 294. The list is `.rich-list` unless the row says otherwise:
a header is 42 px high, a row 48 px.

| State | The list | What is seen |
|---|---|---|
| `rest` | at its start | Nothing is pinned. The header of A is the list's own, at 0 |
| `pinned` | 202 px in, inside B | The copy of B at `y = 0`, the cue under it, the rows of B from 42 px down |
| `handover` | 400 px in, the header of C 20 px below the top edge | The copy of B at `y = −22`, a strip of 20 px, the cue at 20 px, the list's header of C from there |
| `plain` | no style class, 150 px in | As `pinned`, on `--view-bg-color`, rows of 22 px |
| `sidebar` | `.navigation-sidebar` on a `.sidebar-pane`, 150 px in | As `pinned`. The pane's colour shows through header and rows alike |
| `refresh-gap` | at its start, the refresh view's 48 px gap open | Nothing is pinned. The header of A lies 48 px lower, with the list |
| `displaced-top` | at its start, displaced 46 px past it | Nothing is pinned. The header of A lies 46 px lower |
| `displaced-end` | at its end, displaced 46 px past it | The copy of D and the cue have left the view with the pane. The header of E is 14 px below the top edge |
| `boxed-first` | look only: a boxed page, 40 px in | The first group's title in a 30 px strip. The card's upper edge is under it and the card is cut straight |
| `boxed-middle` | look only: 120 px in | Rows of the first card pass under its title |
| `boxed-last` | look only: 190 px in | The first card's last row, both lower corners intact, and the next title below |
| `boxed-separate` | look only: `.boxed-list-separate`, 120 px in | Every row is its own card and is cut straight |

`refresh-gap`, `displaced-top` and `displaced-end` are the three rows of
[touch-arbitration.md](touch-arbitration.md), point 4, in the order of its table. The wrapper does
nothing for them: it is inside the pane, and the pane is what moves. `displaced-end` is the only
one in which a held header is seen to travel, and it travels out. The four `boxed-` rows are
signed here for their look and are not built by P56. See "Boxed lists".

## Boxed lists

`.boxed-list` is a rule on `list`, the node of `GtkListBox` (`_lists.scss:520`, `:556`). A
`GtkListView` cannot carry it. A boxed page with sections is a column of list boxes, each under a
title in `.heading`, 6 px apart (`_preferences.scss:6-9`): there is no model with sections, no
header factory and no list that recycles. The mechanism above has nothing to hold on to there, and
P56 does not build it. The HIG names the boxed list for "a short list" (`boxed-lists.rst:9`), which
is the opposite of where a pinned header helps.

The look is decided all the same, so that a later phase chooses nothing about it.

| Decision | Value | Reason |
|---|---|---|
| The corners | the pinned title has none and rounds none. It is a strip of the page across the whole width, and a card is cut straight at its lower edge | What a top bar does to a boxed list that scrolls under it. The card's own 12 px corners are the first and the last row's, and they pass under the strip untouched |
| First section | the card's upper corners go under the strip with the first row | `boxed-first` |
| Last row of a section | keeps both lower corners until it has passed | `boxed-last` |
| `.boxed-list-separate` | the same. Every row is a card, and every card is cut straight | `boxed-separate` |
| The strip | the title in `.heading`, 6 px above and below, 12 px at the sides | 6 px is the group's distance between title and card, and 12 px the page's side margin, so the title does not move when it is pinned |
| Behind it | the page. The content is clipped as above | The same rule as for a list |

## CSS nodes and stylesheet

```
pinned-header                    PrielPinnedHeader
├── listview[.…]                 the app's list
├── listview.pinned[.…]          the copy, with the list's classes
│   ╰── header                   built by the list's header factory
╰── undershoot.top               the cue
```

`src/stylesheet/pinned-header.css`, in whole:

```css
pinned-header > listview.pinned {
  padding: 0;
  margin: 0;
  border: none;
  border-radius: 0;
  box-shadow: none;
}

pinned-header > undershoot.top {
  min-height: 40px;
  box-shadow: inset 0 1px color-mix(in srgb, var(--shade-color) 75%, transparent);
  background: linear-gradient(to bottom,
                              color-mix(in srgb, var(--shade-color) 75%, transparent),
                              transparent 4px);
}

@media (prefers-contrast: more) {
  pinned-header > undershoot.top {
    box-shadow: inset 0 1px color-mix(in srgb, currentColor var(--border-opacity), transparent);
  }
}
```

The cue is a widget of 40 px height across the wrapper's width at `y = strip`, child-visible while
the strip is above 0, and it cannot be targeted. It has the stock node's 40 px
(`gtkscrolledwindow.c:199`) and paints in its first 4 px only: the same box as stock, so the same
rasterisation of the gradient, to the pixel in every colour variant. The high-contrast line is the
mixin's `$border_color` (`_drawing.scss:67-69`, `_colors.scss:263`). The wrapper sets
`GTK_OVERFLOW_HIDDEN` on itself (`gtkwidget.h:531`), so that a copy on its way out paints nothing
above the list. The provider is bound to the settings as the others are, see `refresh-view.md`.

## The focused row

A list view scrolls a row that takes the focus to its own upper edge, and with a header held
there that is under the header. The wrapper moves it out.

| Decision | Value | Reason |
|---|---|---|
| Trigger | `notify::focus-widget` of the wrapper's root, when the root is a `GtkWindow` (`gtkwindow.c:1110`) and the new focus is the list or inside it (`gtk_widget_is_ancestor`, `gtkwidget.h:610`). The handler sets a flag and queues an allocation. The wrapper connects in `root` and disconnects in `unroot` | The focus is the only thing that says a row was aimed at. A row that the finger scrolls under the header stays there, as a row that the finger scrolls out of the view stays out |
| The rule | in `size_allocate`, after step 7, with the flag set: clear it. `r` is the ancestor of `gtk_root_get_focus` (`gtkroot.h:43`) whose parent is the list (`gtk_widget_get_parent`, `gtkwidget.h:460`). If the strip is above 0, `r` is child-visible and `top (r) < H`, lower the vertical adjustment's value by `H − top (r)`, allocate the list again and run steps 2 to 7 again. Once per allocation | Same frame, no animation: the stock scroll to a focused row is a jump too |
| The first row | if `r` directly follows the first header, whose `start` is 0, the value goes to the adjustment's `lower`, provided the lower edge of `r` is still in the view there. Otherwise the rule above | More lies above that row than `H`: the padding of the list, and what a taller first header has that the copy leaves out. *Measured* with the Home key: the list rested 6 px below its start in a `navigation-sidebar`, and 82 px below it under a first header of 124 px (#24) |
| `H`, not the strip | the distance is taken from the whole header | During a handover the strip is short and grows back as the list moves. *Measured:* with the strip, 3 of 82 focus moves left the row under the header. With `H`, 0 |
| Measured | 82 focus moves by `gtk_list_view_scroll_to` with `GTK_LIST_SCROLL_FOCUS` (`gtklistview.h:93`), rows 60 down to 10 and 10 up to 39. Without the rule the focused row was under the copy in 47 frames. With it in 0, and the list was moved 46 times | |
| A tap on a row that is half under the header | focuses it, and the list moves by the covered part | Stock does the same to a row that is half out of the view |

## Motion

The block has no animation. No row below runs on a clock, has a duration, a spring or an easing,
and none has a frame callback. Every position is read from the list's layout in the allocation of
the frame that shows it, so whatever moves the list moves the header: a finger, the kinetic scroll,
the scroll view's fling, a wheel, a key, the scrollbar or the app. "Reduced" is
`gtk-interface-reduced-motion`. "Off" is `gtk-enable-animations` FALSE. Neither can change a row,
because there is nothing to shorten or to skip: both columns say "same" and mean it. `top (x)` is
the upper edge of a child of the list against the wrapper, `H` the copy's height, 42 px in the
references.

| # | Trigger | Changes | From, to | Driver | Clamp | Reduced | Off |
|---|---|---|---|---|---|---|---|
| H1 | the list is at rest | nothing. No allocation is queued and nothing is drawn anew | | none | | same | same |
| H2 | scrolling down into a section: `top` of its header goes from 0 to −1 | the copy appears at `y = 0`, the strip goes to `H`, the cue appears under it. The list's own header is 1 px out and no longer drawn | strip 0 to `H`, in one frame | the list's position. No animation | `y` in −`H` to 0 | same | same |
| H3 | scrolling on inside the section | nothing of the block's. The rows pass under the strip | `y = 0` | none | | same | same |
| H4 | scrolling up out of a section: `top` of its header comes back to 0 | the copy and the cue disappear, the strip goes to 0. The list's own header is drawn in the same place | strip `H` to 0, in one frame | the list's position. No animation | | same | same |
| H5 | the handover, forwards: `top` of the next header goes from `H − 1` to 0 | the copy's offset and the strip, 1 px for each px of the list | `y` −1 to −`H`, strip `H − 1` to 0 | the list's position, 1:1. No animation | `y = MIN (0, top (n) − H)` | same | same |
| H6 | the handover, backwards: `top` of a header goes from 0 to `H − 1` | the copy of the section before it comes down | `y` −`H` to −1, strip 0 to `H − 1` | as H5 | as H5 | same | same |
| H7 | a fling that crosses three sections, or a jump by the scrollbar, a key or `gtk_list_view_scroll_to` | each frame shows the header of the section at the top edge of that frame, at that frame's offset. A handover that falls between two frames is not shown, and nothing is interpolated | | the list's position. No animation | as H5 | same | same |
| H8 | the refresh view's gap opens or closes | nothing of the block's. The refresh view allocates the wrapper lower | | the refresh view, `refresh-view.md` | | its rows | its rows |
| H9 | the scroll view displaces the pane | nothing of the block's. The pane is drawn translated, and the wrapper is in it | | the scroll view, `scroll-view.md` | | its rows | its rows |
| H10 | the focus moves to a row under the header | the vertical adjustment, by `H − top (r)`, or to its start for the first row | in one frame | the rule of "The focused row". No animation | | same | same |
| H11 | `H` changes: the text size, the width, or a section whose header is taller | the strip and the place of the cue | old `H` to new, in one frame | the allocation. No animation | nothing is pinned above half the wrapper's height | same | same |
| H12 | the model changes | the pinned section is found anew. The slice follows when `start` or `end` changed | in one frame | the allocation. No animation | | same | same |

### Reasons, by row

- **H2, H4.** The copy appears where the list's own header is, to the pixel, with the same box
  and the same classes, so the change from one to the other cannot be seen. Only the cue appears,
  and it appears when the first pixel of a row has gone under the header, which is what it says.
  A fade of the cue would be the block's only clock, and it would lag a finger.
- **H5, H6.** See "The handover". The numbers for `H` of 42: the push starts with the next header
  at 41 px and ends with it at 0.
- **H7.** *Measured:* twelve frames of 937 px each across sections of 2, 12, 1 and 3 rows, and
  jumps of 20 000 px. The painted header was the one of the frame's layout in all of them. A
  header that showed every section it flew past would have to flash three titles in a frame.
- **H8, H9.** [touch-arbitration.md](touch-arbitration.md), point 4 and decision 4. Their motion
  is M1 to M17 of `refresh-view.md` and the rows of `scroll-view.md`, and their reduced motion is
  decided there.
- **H10.** The stock list jumps to a focused row. A second, animated movement after that jump
  would move the row twice.
- **H11.** *Measured:* 42 px at 100 % and 60 px at 200 %.

## Variants

| Variant | What changes | Reason |
|---|---|---|
| Dark | nothing of the block's. The copy has the list's colours, and the cue is `--shade-color` | |
| High contrast | the cue's line is the border colour, `currentColor` at `--border-opacity`, as the stock undershoot's (`_drawing.scss:67-69`). The header itself gets nothing: stock adds nothing to `listview > header` under `prefers-contrast: more` | the edge under the header must not rest on a 7 % shade |
| RTL | nothing of the block's. The header is built by the app's factory under the list's classes and mirrors as the list's own does. The cue is symmetric | |
| Large text, 200 % | `H` is the header's natural height, *measured* 60 px for a one-line header. The strip is never more than `H`, and never more than half the wrapper's height: above that nothing is pinned. Of 294 px, 60 px are 20 % | the header grows with the text, and the list keeps at least half of the view at any size |
| Narrow | a header whose label wraps is measured for the wrapper's width, and `H` follows | |
| Reduced motion, animations off | nothing | see "Motion" |

The gate renders `handover` in light, dark, `hc` and `hc-dark` with `dev/variants.sh all`. RTL
and large text are set in-process by P56's tests (`dev/variants.sh:9`).

## Accessibility

| Decision | Value | Reason |
|---|---|---|
| Role of the wrapper | `GTK_ACCESSIBLE_ROLE_GENERIC` | it is a container with no meaning of its own, as the scroll view is (`src/priel-scroll-view.c:1345`) |
| The copy | hidden from assistive technology entirely: `gtk_accessible_update_state (copy, GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1)` (`gtkaccessible.h:217`), once, when it is built. An accessible in that state is not presented, and its children are reached only through it (`gtkaccessible.c:1413-1443`, `a11y/gtkatspicontext.c:683`, `:732`, `:2129`) | the header is in the list already. A second list with a second row header of the same name would be read twice |
| The list's own header | carries the semantics, untouched: role `GTK_ACCESSIBLE_ROLE_ROW_HEADER` (`gtklistheaderwidget.c:243`), in its place among the rows. It exists as a widget for as long as rows of its section are on screen, pinned or not | stock, and the reading order meets it before its rows |
| The cue | `GTK_ACCESSIBLE_ROLE_PRESENTATION` | decoration |
| When the pinned section changes | nothing is announced, by nobody | A screen reader moves by focus and by its own cursor and meets the list's header on the way. The pinned copy is for an eye that has lost the header. An announcement at every section a fling crosses would talk over the rows |
| Focus | `gtk_widget_set_can_focus (copy, FALSE)` (`gtkwidget.h:377`): neither the copy nor anything in it takes the focus or is a tab stop. The Tab order is the list's, as without the wrapper | the header's control is in the list's own header for the keyboard. Finding 6 |
| The focused row | is never left under the header by a move of the focus, see "The focused row" | a focus that cannot be seen is a defect |
| By keyboard | nothing new. The block has no key, no action and no gesture | |
| Touch target | none of the block's. A control in the header is the app's, and so is its size | |
| Reduced motion, animations off, high contrast, RTL, large text | see "Motion" and "Variants" | |

**Strings.** The library adds none. The header's text is the app's, built by the app's factory,
and nothing is announced. The catalogue of the gettext domain `priel` does not change, so there
is no table of msgids here.

P56's a11y tests assert: that the copy is not presented while a header is pinned, and that the
accessible tree of the wrapper's list is the same with and without the wrapper. That the list's
own header has its role in `rest`, `pinned` and `handover`. That `priel_announce ()` is not called
by a scroll across three sections, with `priel_announce_set_hook`
(`src/priel-announce-private.h:25`). That Tab from before the list to after it visits the same
widgets with and without the wrapper. And the rule of "The focused row" for an arrow key upwards
in `pinned`.

## Where it may appear

- **For** a long list in groups whose group matters while reading: contacts by letter, a call
  log or messages by day, files by date, a timetable by line.
- **Not for** a list of three sections of two rows, or any list whose sections are mostly shorter
  than half a view. The header would change with every flick and hold nothing.
- **Not on a boxed page.** See "Boxed lists".
- **Only a vertical `GtkListView`.** A grid has no header factory, and a `GtkColumnView` already
  holds its column titles in the place a pinned header would take. Both are later specs.
- **The header factory is a `GtkSignalListItemFactory`.** Finding 4.
- **A header is short:** a line of text, at most with a control beside it. No text entry, because
  the copy takes no focus. A header above half the view is not pinned.
- **A header that shows `start` or `end`** of its `GtkListHeader` shows other numbers in the copy.
  `item` and `n-items` are right. Finding 2.
- **Inside the scrolled window:** the wrapper is the child of a `PrielScrollView` or of a
  `GtkScrolledWindow`, and the list is the child of the wrapper. A refresh view goes around all of
  it. One wrapper per list.
- **The app's `undershoot-top`** on the scrolled window stays the app's. It then draws its line at
  the upper edge of the pinned header as well, as it does over the list's own.

The API cannot enforce the first three. The header documentation says them in these words.

## API

One public class. It is final and buildable, and no version macro is added before decision 0001.
GTK's types are named in the header.

`PrielPinnedHeader`, a `GtkWidget` that implements `GtkScrollable` and `GtkBuildable`, CSS name
`pinned-header`. An app says what a section is the way GTK asks for it and in no other: the
list's model is a `GtkSectionModel`, and the list has a header factory. The block takes neither.
It has no factory, no model, no title and no switch of its own.

| Member | Type | Default | Meaning |
|---|---|---|---|
| property **child** | `GtkListView`, nullable | none | the list whose section headers are pinned. The wrapper is its parent. It notifies |
| property **hadjustment**, **vadjustment**, **hscroll-policy**, **vscroll-policy** | `GtkScrollable`'s | | overridden, and bound to the child's in both directions with `G_BINDING_SYNC_CREATE`, as `adw-clamp-scrollable.c:441-453` does |

```c
#define PRIEL_TYPE_PINNED_HEADER (priel_pinned_header_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielPinnedHeader, priel_pinned_header, PRIEL, PINNED_HEADER, GtkWidget)

PRIEL_API GtkWidget   *priel_pinned_header_new       (void);
PRIEL_API GtkListView *priel_pinned_header_get_child (PrielPinnedHeader *self);
PRIEL_API void         priel_pinned_header_set_child (PrielPinnedHeader *self, GtkListView *child);

PRIEL_API void         priel_pinned_header_scroll_to_section (PrielPinnedHeader *self, guint position);
```

**`scroll_to_section`** (#42) goes to the section that an item is in and puts its header at the top.
`gtk_list_view_scroll_to ()` scrolls only as far as it has to, so apps with a letter index measured
for several frames where the header had ended up. The wrapper knows it in the same allocation. *Measured*
with 16 sections and rows of 34 to 124 px, 57 jumps in a scrolled window and in the scroll view: the header is
at 0 px in the next frame and 120 ms later, or the list is at its end. It jumps, as the list view's own
function does, and moves neither the focus nor the selection.

**Between the scroller and the wrapper** another `GtkScrollable` may stand, such as `AdwClampScrollable`
for a list that stays narrow in a wide window (Calls, #42).

In a `.ui` file a `<child>` is the list, as for the scroll view (`src/priel-scroll-view.c:1349`):

```xml
<object class="PrielScrollView">
  <property name="child">
    <object class="PrielPinnedHeader">
      <property name="child">
        <object class="GtkListView" id="list">
          <style><class name="rich-list"/></style>
        </object>
      </property>
    </object>
  </property>
</object>
```

The model, the row factory and the header factory are set on `list` in C, where a signal factory
gets its handlers.

| Behaviour | Value |
|---|---|
| Measuring | the wrapper's request, request mode and expand flags are the list's |
| Border | `get_border` is not implemented, see "It is not a new surface" |
| What it sets on the list | nothing. No class, no property, no controller. It reads the list's classes, model, header factory and orientation, and it sets the header factory to `NULL` and back once, see "Where the position comes from" |
| Without a child | it measures 0 and draws nothing |
| The copy | built with the wrapper and kept for its life. Its slice has size 0 while nothing was ever pinned |
| The cue | an `AdwBin` built with `css-name` `undershoot` (`gtkwidget.c:1648`), the class `top`, the role above, `can-target` and `can-focus` FALSE |
| Overflow | `GTK_OVERFLOW_HIDDEN` on the wrapper |
| Signals, actions | none |

`src/priel-pinned-header-private.h`, the test seam. The scroll position is driven through the
public vertical adjustment.

```c
/* FALSE when nothing is pinned. start and end are the pinned section's, in items of the list's
 * model. offset is the copy's y, from -height to 0. height is H. */
gboolean priel_pinned_header_get_pinned (PrielPinnedHeader *self,
                                         guint             *start,
                                         guint             *end,
                                         int               *offset,
                                         int               *height);
```

## Retirement

G12 asks GTK for this block: a `GtkListView` that holds the header of the section at its upper
edge.

**What Priel deletes.** `src/priel-pinned-header.{c,h}`, `src/priel-pinned-header-private.h`,
`src/stylesheet/pinned-header.css` and its line in `src/priel.gresource.xml`, the three test
files, `tests/reftests/pinned-header/`, `demo/prototypes/pinned-header-demo.c` and this spec. No
string goes, because there is none. Nothing in `behaviour/` goes. The preset is not touched.

**What an app changes.** It takes the `PrielPinnedHeader` out from between its scrolled window
and its list, which is three lines of a `.ui` file or one call, and sets the property stock gives
the list. Nothing else.

**What survives untouched.** The model, the sections, the row factory, the header factory and
every handler in a header. They were GTK's types on GTK's list all along, and the wrapper never
held any of them. The migration is "drop the wrapper". If stock runs a `GtkBuilderListItemFactory`
for its pinned header, an app may go back to one, and need not.

**Alias or deprecation cycle.** A type alias cannot carry an app across, because stock will have
a property on the list and no widget around it. A deprecation cycle does it, for one release:

1. Built against a GTK that pins by itself, `PrielPinnedHeader` keeps its type and its property,
   sets stock's property on its child, builds no copy and no cue and pins nothing itself. It is
   then a `GtkScrollable` that passes everything through. Type and functions are marked
   deprecated.
2. One release later the type is removed.

**If stock changes underneath before that.** The block leans on finding 3. A GTK that no longer
keeps the header widget of the section at the upper edge makes step 3 find no header, and nothing
is pinned: the list is then a stock list. P56's test with a section of 400 rows fails in that
case, which is how it is noticed.

## Follow-ups for other phases

These are outside this file and are in the P55 report:

- **P56, the files.** `src/stylesheet/pinned-header.css` as in "CSS nodes and stylesheet", listed
  in `src/priel.gresource.xml`. The cue's 40 px are in the CSS file, so no `px` reaches C. The
  wrapper's `snapshot` pushes a clip and snapshots three children and draws nothing itself, which
  is what P56's rule about `snapshot` asks for.
- **P56, the references.** The eight states without `boxed-` get a `<state>.ui` with the widget.
  The four `boxed-` states have a reference and no widget, and P56's visual gate leaves them out.
- **P56, the bench.** Finding 1. If `bench/analyse.py` fails on the frames in which the section
  changes, that is a stop and report with the numbers. The one known lever is a slice of one row
  in place of the whole section, which makes `n-items` 1 in the copy's header, and it is Pascal's
  to pull, see decision 4.
- **P56, the touch.** V47, V48 and V49 of [touch-arbitration.md](touch-arbitration.md) are
  P56's. V49 picks the copy's header, as *measured* here.
- **P56, the demo.** A header factory of the demo's that is a `GtkSignalListItemFactory`, with a
  section of at least 400 rows among the 1,000, and sections of one row.
- **The plan, the evidence.** `docs/plan/v2/README.md:50` and the brief name browser and settings
  as apps that wrote the header by hand. The header is in `contacts/src/ct-list.c:229` and in
  `dialer/src/contacts-page.c:308-323`. A search of `browser/` and `settings/` found none.
- **The plan, the wording.** The brief's goal is "a boxed-list section header". The block is a
  section header of a `GtkListView`, which has no boxed form. See "Boxed lists".
- **The probe.** `tests/reftests/pinned-header/probe.py` is the prototype of the mechanism and
  P56's source for the order of the calls. It goes when the widget's own tests cover it.

## Findings

1. **A change of the pinned section costs a rebuild of the copy.** The slice changes, and the
   copy's list view drops its children and builds the new section's header and up to 200 empty
   rows (`gtklistview.c:37`). *Measured* in the probe, in Python, under a headless compositor:
   the slowest allocation of a run was between 6 and 41 ms over some twenty runs, nearly all of it
   in the copy, in the 7 to 20 frames of a run in which the section changed. With a slice of one
   row three runs gave 5, 8 and 19 ms where the whole section gave 12, 13 and 33 ms beside them. A frame at 60 Hz is 16.7 ms. The frames in between cost a walk
   over the list's children and nothing else. P56's bench on `bench/traces/flick.trace` is the judge
   ("Follow-ups").
2. **In the copy's header `start` is 0.** The copy's model is a slice, so its `GtkListHeader`
   counts from the section's first row: `start` 0 and `end` the section's length, where the
   list's own says 2 and 14. `item` and `n-items` are the list's. *Measured.* No public call sets
   them.
3. **The block leans on how the list is built, not on a promise.** That the header widget of the
   section at the upper edge exists while its rows are on screen is in
   `gtklistitemmanager.c:1314-1339` and in no header or documentation. It held in every frame
   measured, 10 000 px into a section of 400 rows too. If it stops holding the block pins nothing
   ("Retirement").
4. **The header factory must be a `GtkSignalListItemFactory`.** `bind` is the only public way to
   learn which child of the list is a header and which section it stands for. A
   `GtkBuilderListItemFactory` has no signal, so an app that writes its header in a `.ui`
   template moves it to C to use the block.
5. **The wrapper moves the list after a move of the focus.** It lowers the adjustment by up to
   `H` in the allocation that follows, which adds to a stock rule: the list has already scrolled
   the focused row to its own edge ("The focused row"). It reads `GtkWindow:focus-widget`, so in
   a root that is no `GtkWindow` the rule is off.
6. **A control in a pinned header is the pointer's and the finger's only.** The copy takes no
   focus. The keyboard reaches the same control in the list's own header, which is scrolled out
   while its copy is pinned. That is where stock leaves it without the block as well.
7. **The brief's first option contradicts P50.** "An overlay above the scrolled window" is the
   sibling that finding 6 of [touch-arbitration.md](touch-arbitration.md) rules out. This file
   follows P50.
8. **A boxed list cannot have the block.** `.boxed-list` is a rule for `GtkListBox`, and header
   factories are `GtkListView`'s. The four `boxed-` references fix the look and nothing builds it.
9. **Two of the three apps named as evidence have no such header.** See "Follow-ups".
10. **The gate renders the references at 320 × 120.** This file's numbers are for 360 × 294. At
    the gate's size the references load and show the upper 120 px.
11. **The cue is drawn by the wrapper and not by the scrolled window.** The stock node cannot be
    moved under the header without `get_border`, and a border that changes while the list
    scrolls leaves the scrollbar where the last allocation of the scrolled window put it
    (`gtkscrolledwindow.c:3238`). So the wrapper repeats three stock declarations on a node of
    its own.

## Decisions for sign-off

1. **A wrapper around the app's `GtkListView`,** child of the scrolled window, with a second
   stock list view over a slice of the same model as the pinned copy. Public API only. Findings
   1 to 4 are the price.
2. **The handover is a push, 1:1.** It starts with the next header `H − 1` px below the top edge
   and is complete with it at 0. No crossfade, no swap, no clock.
3. **No surface, and the stock undershoot as the cue.** The rows are clipped at the header's
   lower edge, not covered, and a 1 px line with a 4 px gradient of `--shade-color` marks the cut
   while a header is pinned. Recommended. The alternative is no cue, which is closest to "nothing
   new is drawn" and leaves glyphs cut at an edge nobody can see on a plain view.
4. **The copy's slice is the whole section.** Its header then has the list's `item` and
   `n-items`, at the cost of finding 1. Recommended. The alternative is a slice of one row:
   cheaper, and a header that shows a count shows 1.
5. **A `GtkSignalListItemFactory` for the header is required.** There is no alternative from
   public API. Finding 4.
6. **A header above half the view is not pinned.** The block's own number. The alternative is to
   pin at any height, which at large text can leave a list of two rows.
7. **A row that takes the focus is moved out from under the header.** Recommended. The
   alternative leaves stock alone, and an arrow key upwards then puts the focus where it cannot be
   seen.
8. **The copy is hidden from assistive technology, nothing is announced and the library gets no
   string.** Recommended. An announcement would need a name for a section, which is a property
   that retirement would have to take away from every app.
9. **The API is one property,** `child`, typed `GtkListView`. No switch, no title, no property
   that says which section is pinned.
10. **Boxed lists get a look and no widget.** The references `boxed-first`, `boxed-middle`,
    `boxed-last` and `boxed-separate` are signed for their look. Finding 8.
11. **Only a vertical `GtkListView`.** Grid and column view are later specs.
12. **Retirement is "drop the wrapper",** with one release in which the wrapper passes through to
    stock. The app's model and factories are never touched.

The device review of P66 checks decision 3 by eye on the 6T, in light and in dark on a sidebar,
and finding 1 by feel on a fling through the contacts list.

Signed off: 2026-11-28 (orchestrating session, by delegation per 0008: all twelve as recommended)
