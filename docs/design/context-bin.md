# `PrielContextBin`, specified

The spec for context menus on rows. It starts with an audit of GTK's own `GtkPopoverBin`, because
Priel never builds beside a public API that is enough. P18 builds from this file and chooses
nothing: no anchor, no class, no string. A gap here means stop and report.

Written 2026-11-26 by `paid-opus` with Fable (plan phase P17). Values come from
[adwaita-vocabulary.md](adwaita-vocabulary.md), "Context menus". Numbers marked *measured* come
from `tests/popover-bin-audit.c` under `dev/headless-run` on 2026-11-26, against GTK 4.24.1,
libadwaita 1.10.0 and mutter 51.1. Line numbers of GTK and libadwaita sources refer to GTK
`4.23.2-118-gd706775788` and the libadwaita checkout beside it. No widget exists yet, so nothing
here was measured on one.

## The widget in one paragraph

The bin wraps a row's content and gives the row a context menu from a `GMenuModel`. A secondary
click, a long press with a finger, the Menu key and Shift+F10 open the same menu. It looks and
sits like the context menus libadwaita builds for its sidebar and its tabs: no arrow, aligned to
the start, at the press point, or at the row's bottom start corner when it was opened from the
keyboard. While the menu is open the row is tinted like a hovered row. Inside, the bin is one
`GtkPopoverBin`. GTK's widget does the input and owns the popover, and the bin adds what the
audit found missing for a row in a list.

## The audit

One test per line, `/popover-bin/<path>` in suite `display`. A gap is registered with
`should_fail: true`, so the suite turns red on the day GTK closes it. 12 lines are met and 11 are
gaps. "Stock" is a `GtkPopoverBin` with `handle-input` TRUE and a `menu-model`, as the child of
the second `GtkListBoxRow` of three. "Configured" is the same bin with a popover handed over
through `gtk_popover_bin_set_popover`: a `GtkPopoverMenu`, position bottom, no arrow, `halign`
start.

| # | Requirement | Test path | Measured | Result |
|---|---|---|---|---|
| 1 | Secondary click opens the menu | `01-inputs/secondary-click` | 1 map | met |
| 1 | Touch long press opens it | `01-inputs/long-press` | 1 map | met |
| 1 | Shift+F10 with the focus inside the bin | `01-inputs/keyboard-focus-inside` | 1 map | met |
| 1 | Menu key and Shift+F10 on the focused row | `01-inputs/keyboard-on-row` | 0 maps. The shortcut controller sits on the bin, and a key goes from the row upwards, never down to its child | **gap** |
| 2 | Movement past the drag threshold cancels | `02-movement-cancels` | 0 maps | met |
| 3 | A tap still activates the row | `03-release/tap-activates` | 1 activation, 0 maps | met |
| 3 | The release after a long press activates nothing | `03-release/long-press-does-not` | 0 activations. The row is `:active` 250 ms into the press and no longer when the menu maps | met |
| 4 | The popover points at the press point | `04-menu/at-press-point` | a `pointing-to` rectangle of 1 × 1 at the press. The menu itself is at 421,191 for a press at 481,178, 120 × 76: centred under the point, below an arrow, which the next two lines count | met |
| 4 | No arrow | `04-menu/no-arrow` | `has-arrow` TRUE | **gap** |
| 4 | Start-aligned | `04-menu/start-aligned` | `halign` fill | **gap** |
| 4 | The same, configured | `04-menu/configured` | press 481,178, menu 481,179 | met |
| 5 | Keyboard: bottom start corner | `05-keyboard-anchor/stock` | bin corner 2,202, menu 900,214: centred under the whole bin | **gap** |
| 5 | The same, configured | `05-keyboard-anchor/configured` | menu 2,202 | met |
| 5 | The same, configured, RTL | `05-keyboard-anchor/configured-rtl` | bin corner 1918,202, menu 1798,202, 120 wide: its end edge on the corner | met |
| 6 | The row has `.has-open-popup` | `06-open-class-on-row` | on the child 1, on the row 0 | **gap** |
| 7 | The row's edge opens the menu | `07-row-edge` | the row starts at x 0, the bin at x 2. A press at x 1 opens nothing | **gap** |
| 8 | A setup moment before the menu maps | `08-setup-menu` | no such signal | **gap** |
| 9 | A haptic when a touch opens it | `09-haptic` | 0 calls to `org.sigxcpu.Feedback` | **gap** |
| 10 | Without a menu Alt+Left goes back | `10-back/alt-left-pops` | visible page Root | met |
| 10 | Without a menu the Back key goes back | `10-back/back-key-pops` | visible page Root | met |
| 10 | Alt+Left closes an open menu | `10-back/alt-left-closes-menu` | visible page Top, popover still mapped. The key is swallowed | **gap** |
| 10 | The Back key closes an open menu | `10-back/back-key-closes-menu` | the same | **gap** |
| 11 | The accessible `has-popup` property | `11-has-popup` | bin role `generic`, `has-popup` unset on the row and on the bin | **gap** |

Three notes on the measurements:

- The 1 px in "menu 481,179" is GTK's. `gtk_popover_set_pointing_to` stores a rectangle of at
  least 1 × 1 (`gtkpopover.c:2263`), so a menu at the press point starts 1 px below it.
  libadwaita's own menus have the same pixel.
- Requirements 4 and 5 are gaps of the popover GTK builds from a model, and a configured popover
  closes all of them. So the bin builds its own popover and writes no geometry.
- Requirement 10 reads "one Back, one level", see decision 7. The audit pins that reading.

A platform finding beside the audit, and no gap of GTK: mutter 51.1 crashes when a touch opens a
popup on a seat that has no keyboard (`meta_wayland_keyboard_can_popup`). 51.2 also crashes when a popup
opens after the seat's only keyboard went away (`meta_wayland_xdg_popup_apply_state`, 2026-12-24). `bench/inject` works
around it by sending one key first. A phone without a keyboard on the seat would hit it.

## Recommendation

Outcome: B

A thin `PrielContextBin` that wraps one `GtkPopoverBin` and closes the eleven gaps. Three of them
are configuration an app could do itself: the arrow, the alignment and the keyboard anchor. The
other eight need work on the row: the class, the edge, the keys of the focused row, the setup
moment, the haptic, Back with its two lines, and `has-popup`. That work
is what Fractal, Paper Plane and Curlew each wrote by hand, and the audit shows it is still
needed with GTK's widget.

The alternative is outcome A: no widget, a documentation page with the host pattern and a
configured popover, and each app wires the eight itself. It is the smaller library and it leaves
the problem where the concept found it.

The bin is never a second implementation. Gestures, the shortcut, the `menu.popup` action, the
popover's parenting and its placement stay GTK's. `GtkPopoverBin` is a final type, so the bin
holds one as its only child and does not derive from it.

**No new GTK minimum.** `GtkPopoverBin` is new in GTK 4.22. Priel's `meson.build:20` already asks
for `gtk4 >= 4.24`, and for `libadwaita-1 >= 1.10`.

## What the bin adds to `GtkPopoverBin`

"The inner bin" is the `GtkPopoverBin`. "The host" is the row the menu belongs to, see "Hosting
in a row". The bin "has a menu" when `menu-model` is set and holds at least one item.

| Gap | What the bin does | With |
|---|---|---|
| 4, 5 | builds the popover itself and hands it to the inner bin: `gtk_popover_menu_new_from_model`, position bottom, `has-arrow` FALSE, `halign` start. The inner bin then places it at the press point, or with no point at its own bottom start corner | `gtk_popover_bin_set_popover`. The four calls of `adw-sidebar.c:1154` |
| 1 | adds a shortcut controller to the host with GTK's menu trigger. It calls `gtk_popover_bin_popup` on the inner bin | `gtk_shortcut_trigger_create_for_menu`, `gtk_widget_add_controller` |
| 6 | adds `has-open-popup` to the host when the popover maps and removes it when the popover unmaps | the popover's `map` and `unmap`, as `gtkpopoverbin.c:119` does for the child |
| 7 | nothing in C. The list carries `flush-rows`, see "Hosting in a row" | CSS |
| 8 | emits `setup-menu` when the popover's `pointing-to` is notified while the popover is not visible | see below |
| 9 | fires the `long-press` haptic once when the popover maps after a touch | `ebb_haptics_fire (…, EBB_HAPTIC_LONG_PRESS)`, the object made at first use as in `priel-refresh-view.c:200` |
| 10 | adds a shortcut controller to the popover: the Back key, and Alt+Left, or Alt+Right in RTL, call `gtk_popover_popdown` | the keys `AdwNavigationView` goes back on (`adw-navigation-view.c:2120`, mirrored at `:1192`) |
| 11 | sets `GTK_ACCESSIBLE_PROPERTY_HAS_POPUP` on the host while the bin has a menu | `gtk_accessible_update_property`, as `adw-sidebar.c:1085` |

**The setup moment.** `GtkPopoverBin` has no hook before it opens the menu. Both of its ways to
open call `gtk_popover_set_pointing_to` and then `gtk_popover_popup` (`gtkpopoverbin.c:153` and
`:702`), and the setter always notifies (`gtkpopover.c:2269`). So `notify::pointing-to` on a
popover that is not visible is the moment before every opening, from every input. It is public
behaviour, but the order of the two calls is GTK's to change. P18 pins it with a test: a model
swapped in the handler is the one shown, for each of the four inputs. If GTK ever changes the
order that test fails, and the bin then needs GTK to offer the hook. It is the first upstream
candidate in the report.

**Touch or not.** The haptic needs to know that a finger opened the menu. The bin has a
`GtkEventControllerLegacy` in the capture phase that only watches: `GDK_TOUCH_BEGIN` sets a flag,
`GDK_TOUCH_END` and `GDK_TOUCH_CANCEL` clear it, and it never stops an event. At the setup moment
the opening counts as a touch when the flag is set and the popover has a `pointing-to` rectangle.
A keyboard opening has none.

**No menu.** While the bin has no menu, the inner bin has `handle-input` FALSE and no popover,
the host has no shortcut and no `has-popup`. This matters: with input handling on and no popover,
`GtkPopoverBin` still claims a long press (`gtkpopoverbin.c:186`), and the row would lose its
tap. The bin looks at whether it has a menu when `menu-model` is set and at the model's
`items-changed`, but acts on a change only at rest, which is when the menu is closed and
`setup-menu` is not being emitted. A model that changes while the menu is open changes the menu
in place, and may leave it empty until it closes. The count is of the model's own items. A model
made of sections that are all empty counts as a menu, and an app that builds one unsets the model
instead.

**The host's three marks.** The class, the shortcut and `has-popup` are all the bin ever does to
a widget it does not own. It takes the host at `root` and gives all three back at `unroot`.

## Hosting in a row

The host is the bin's parent when that is a `GtkListBoxRow`, or the item widget of a
`GtkListView`, which is a parent whose own parent is the list view. Any other bin has no host:
the inner bin's child keeps GTK's `has-open-popup`, `has-popup` goes on the bin, and there is no
host shortcut.

`list > row` has 2 px of padding. *Measured:* the row starts at x 0, the bin at x 2, and a press
at x 1 opens nothing. libadwaita has the same problem in its sidebar and removes the padding:
`.navigation-sidebar > row { padding: 0 }`, with the padding back on the row's child and the
comment that the edges would otherwise be unclickable and the menu positioned wrong
(`_sidebars.scss:224`, libadwaita 1.10.0). The bin does the same through `flush-rows`, the list
class that [swipe-bin.md](swipe-bin.md) introduced for every list whose rows hand their padding
to a child.

| Host | Classes on the list | What the stylesheet does |
|---|---|---|
| plain `GtkListBox` | `flush-rows` | row padding 0, the bin's child gets the 2 px |
| boxed list | `boxed-list flush-rows`, or `boxed-list-separate flush-rows` | the same. Separator, radius and focus ring stay on the row |
| rich list | `rich-list flush-rows` | row padding 0 and min-height 0. The bin's child gets `.rich-list`'s `8px 12px` and `min-height: 32px`, and its `border-spacing: 12px` if it is a box |
| navigation sidebar | `navigation-sidebar flush-rows` | row padding 0. The row keeps its 6 px side margin, 9 px radius, 36 px min-height and its hover and selection background. The bin's child, or in form 2 the swipe bin's content node, gets the row's `0 8px` (`_sidebars.scss:192`) |
| `GtkListView` item | the same classes on the list view | the same rules under `listview`. The bin is the list item's child |

The bin is the row's direct child. `AdwActionRow` is itself the row and cannot be wrapped, so its
look comes from the child: a box with 12 px side margins and 50 px minimum height, as the boxed
references of the swipe bin build it. Without `flush-rows` everything but the 2 px rim works.

There are two forms, and the stylesheet below has rules for both.

1. **The holder alone:** row, context bin, child. The padding returns on the child.
2. **With swipe actions:** row, context bin, swipe bin, content. This is the nesting
   [swipe-bin.md](swipe-bin.md) fixes under "With a context menu". The menu belongs to the whole
   row and the popover points at a widget that does not slide. The padding returns on the swipe
   bin's content node, so the action strip still reaches the row's edge. The app gives the context
   bin the swipe bin's `menu-model`, alone or as a section of a larger menu.

In both forms the context bin and the inner bin take `border-radius: inherit`. They draw nothing
themselves. They pass the row's radius on, so a swipe bin inside still clips its strip to a boxed
row's corners.

One touch never does both. A long press gives up once the finger has moved past the drag
threshold, 8 px (`gtkgesturelongpress.c:167`), and the swipe tracker claims at 16 px.

## Geometry

| Decision | Value | Reason |
|---|---|---|
| Size | the child's. The bin and the inner bin add nothing and request what the child requests | A row with a menu measures like the same row without one |
| Menu, pointer and touch | the menu's top start corner at the press point, 1 px below it | libadwaita's own (`adw-sidebar.c:1136`, `adw-tab-box.c`). The pixel is GTK's, see the audit |
| Menu, keyboard, `menu.popup` and `popup ()` | the menu's top start corner at the bin's bottom start corner. In RTL that is the bottom right, and the menu's right edge lies on it | The same sources. With `flush-rows` the bin's corner is the row's corner |
| No room | the popover flips above the point and slides sideways, as every GTK popover does | Nothing is set. `gtkpopover.c:596` |
| Arrow | none | libadwaita's context menus have none. An arrow belongs to a menu that hangs off a button |
| What the menu is | a `GtkPopoverMenu` from the model, with sliding submenus, as `gtk_popover_menu_new_from_model` builds it | Stock |

## States

Every state has a reference built from stock widgets in `tests/reftests/context-bin/`. P18
renders the widget into each state at 360 × 320 and compares, in light, dark, `hc`, `hc-dark` and
RTL. The list is the rich message list of four rows from the swipe bin's references, each row's
content in a bin, form 1. The states change the second row. The popover is a surface of its own
and is not in these images. Its place and shape are asserted as numbers, as the audit does.

| State | How to reach it | Shows |
|---|---|---|
| `rest` | nothing | a stock rich list. Nothing tells that the rows have a menu |
| `pressed` | the host has `GTK_STATE_FLAG_ACTIVE` | the row at 8 % of `currentColor`, the stock `:active` of an activatable row |
| `menu-open` | `priel_context_bin_popup ()` | the row at 4 %, the stock `row.activatable.has-open-popup`, which is the hover colour |

Notes on the references:

- A reference has no `GtkPopoverBin`. An `AdwBin` with the class `holder` stands for the context
  bin and the inner bin together.
- The reference CSS holds the stylesheet below under that class name, the `list` half of each
  selector only. `pressed` gives the row a class with the stock `:active` colour, because a `.ui`
  file cannot set a state flag. `menu-open` puts `has-open-popup` on the row itself and lets
  libadwaita's rule draw it.
- Form 2 at rest is the swipe bin's own `rest` reference. Whichever of P14 and P18 lands second
  adds that test: the rows of `tests/reftests/swipe-bin/rest` with a context bin between row and
  swipe bin render pixel for pixel the same.
- A row that is not activatable shows neither tint, with or without a bin. Both rules need
  `row.activatable`.

## CSS nodes and stylesheet

```
row[.has-open-popup]                 the host. Not the bin's node, the class is the bin's doing
└── context-bin
    └── popoverbin                   GtkPopoverBin, GTK's node
        ├── <child>[.has-open-popup] GTK's own class, left as it is
        └── popover.menu             only while the bin has a menu
```

```css
list.flush-rows > row,
listview.flush-rows > row { padding: 0; }

list.flush-rows.rich-list > row,
listview.flush-rows.rich-list > row { min-height: 0; }

list.flush-rows > row > context-bin,
listview.flush-rows > row > context-bin,
list.flush-rows > row > context-bin > popoverbin,
listview.flush-rows > row > context-bin > popoverbin { border-radius: inherit; }

/* Form 1: the padding returns on the child. */
list.flush-rows > row > context-bin > popoverbin > :not(popover):not(swipe-bin),
listview.flush-rows > row > context-bin > popoverbin > :not(popover):not(swipe-bin) { padding: 2px; }

list.flush-rows.rich-list > row > context-bin > popoverbin > :not(popover):not(swipe-bin),
listview.flush-rows.rich-list > row > context-bin > popoverbin > :not(popover):not(swipe-bin) {
  padding: 8px 12px;
  min-height: 32px;
}

list.flush-rows.rich-list > row > context-bin > popoverbin > box,
listview.flush-rows.rich-list > row > context-bin > popoverbin > box { border-spacing: 12px; }

list.navigation-sidebar.flush-rows > row > context-bin > popoverbin > :not(popover):not(swipe-bin),
listview.navigation-sidebar.flush-rows > row > context-bin > popoverbin > :not(popover):not(swipe-bin) { padding: 0 8px; }

/* Form 2: a swipe bin inside. The rules of swipe-bin.css, with the holder in between. */
list.flush-rows > row > context-bin > popoverbin > swipe-bin,
listview.flush-rows > row > context-bin > popoverbin > swipe-bin { border-radius: inherit; }

list.flush-rows > row > context-bin > popoverbin > swipe-bin > .content,
listview.flush-rows > row > context-bin > popoverbin > swipe-bin > .content { padding: 2px; }

list.flush-rows.rich-list > row > context-bin > popoverbin > swipe-bin > .content,
listview.flush-rows.rich-list > row > context-bin > popoverbin > swipe-bin > .content {
  padding: 8px 12px;
  min-height: 32px;
}

list.flush-rows.rich-list > row > context-bin > popoverbin > swipe-bin > .content > box,
listview.flush-rows.rich-list > row > context-bin > popoverbin > swipe-bin > .content > box { border-spacing: 12px; }

list.flush-rows.rich-list > row > context-bin > popoverbin > swipe-bin > .action > image,
listview.flush-rows.rich-list > row > context-bin > popoverbin > swipe-bin > .action > image { margin: 0 12px; }

list.navigation-sidebar.flush-rows > row > context-bin > popoverbin > swipe-bin > .content,
listview.navigation-sidebar.flush-rows > row > context-bin > popoverbin > swipe-bin > .content { padding: 0 8px; }

list.navigation-sidebar.flush-rows > row > context-bin > popoverbin > swipe-bin > .action > image,
listview.navigation-sidebar.flush-rows > row > context-bin > popoverbin > swipe-bin > .action > image { margin: 0 8px; }
```

These are all the rules. They live in `src/stylesheet/context-bin.css`. The first two are also
in `swipe-bin.css`, word for word. Each file is complete without the other, and the same
declaration twice in one provider changes nothing. The bin has no colour, no transition and no
media query of its own: the tints are libadwaita's rules for the row.

The popover is excluded from form 1 because it is a child node of `popoverbin` too, and padding
on it would move the menu's content. Padding on the child and not on `popoverbin` follows
libadwaita's sidebar. Either would open the menu at the edge, since a press on the child's
padding bubbles to the inner bin's gestures.

The library has one loader for the stylesheets of all its widgets: one provider per display at
`GTK_STYLE_PROVIDER_PRIORITY_THEME`, where libadwaita adds its own, so an app's and a user's CSS
still win. The loader binds the provider's `prefers-contrast`, `prefers-color-scheme` and
`prefers-reduced-motion` to the settings. P21 built it, and P18 adds its file to
`src/priel.gresource.xml`. The wording is the same in [refresh-view.md](refresh-view.md) and
[swipe-bin.md](swipe-bin.md).

Every selector that takes padding from a row is more specific than libadwaita's (`list > row`,
`.rich-list > row`), so the order of the providers does not matter.

## Input

Everything in this table is `GtkPopoverBin`'s behaviour with `handle-input` TRUE. The bin sets
nothing and adds only the host shortcut.

| Decision | Value | Reason |
|---|---|---|
| Pointer | a press that `gdk_event_triggers_context_menu` accepts, the secondary button on every platform GTK knows. It opens on the press | `gtkpopoverbin.c:159` |
| Touch | a long press, touch only. The delay is `GtkSettings:gtk-long-press-time`, 500 ms by default, with delay factor 1 | `gtkpopoverbin.c:646`. No number is written anywhere in Priel. libadwaita doubles the delay only where the item can also be dragged, and a row here cannot |
| Cancel | movement past the drag threshold, 8 px by default, before the time is up. The touch then scrolls the list or moves a swipe bin | `gtkgesturelongpress.c:167`. Android cancels at its touch slop and iOS at 10 pt, the same rule |
| A held mouse button | nothing. The long press is touch only | The pointer has the secondary button |
| A pen | its secondary button | The same press as a mouse's |
| Keyboard, focus on the host | Menu key and Shift+F10, through the host shortcut | Gap 1. A row in a list has the focus itself |
| Keyboard, focus inside the bin | the same keys, through the inner bin's own controller. The key stops there and the host's shortcut never sees it | Stock |
| A button in the child | `action-name` `menu.popup` reaches the inner bin's action from anywhere inside the child | Stock. It is the way to offer the menu to people who cannot long press |
| Release after a long press | activates nothing. The long press claims the touch, and the row's own gesture is cancelled | *Measured*, audit line 3 |
| Tap | activates the row as stock. The inner bin denies a primary press | *Measured*, audit line 3 |
| With the menu open | the popover holds a grab. A press outside closes it and does nothing else. Escape closes it. Back closes it, see decision 7 | `gtkpopover.c:1247`, `:933` |

## As a sheet

Added 2026-12-25 for #51: with `sheet` on, a finger gets the menu as a [menu sheet](menu-sheet.md). Off by
default, and then nothing in this section applies.

| Decision | Value | Reason |
|---|---|---|
| What opens the sheet | a long press, and a tap on a button in the row whose action is `menu.popup` | Both are a finger's |
| What opens the popover all the same | a secondary press, the Menu key, Shift+F10, `menu.popup` by a mouse or a key | A pointer has the menu where it is, and the keyboard needs no large rows |
| When the app turns it on | in a narrow window, by a breakpoint or a binding | The bin does not know what is narrow for the app |
| `setup-menu`, the haptic, `.has-open-popup`, no claim without a menu | as with the popover. The class stays until the sheet is closed | The row behind the sheet shows whose menu it is |
| Title | `sheet-title`, best the name of what the row shows; without one the sheet's own, "Menu" | The sheet is not beside the row |
| Actions | `win` and `app`, and each group given with `add_action_group ()`, which also does what `gtk_widget_insert_action_group ()` does | The sheet cannot ask the widgets around the row ([menu-sheet.md](menu-sheet.md), "Where the actions come from"). One call for both forms leaves the app with no more to do |
| The row leaves its window, or loses its menu, while the sheet is open | the sheet closes | As the popover does. In the next idle: the window may be coming apart just then |
| How it gets the touch before the inner bin | a second long press, touch only, on the content, one level below | GTK's bin opens its popover for every long press and cannot be asked not to. The deeper gesture is first, and its claim cancels the other. `menu.popup` is taken in the same place, by a group on the content |

`tests/context-bin-sheet.c` holds each row with injected input.

## Motion

The bin has no motion of its own. The table lists what changes and who drives it, so that P18
tests each line and adds none.

"Reduced" is `gtk-interface-reduced-motion`. "Off" is `gtk-enable-animations` FALSE.

| # | Trigger | Changes | Driver | Reduced | Off |
|---|---|---|---|---|---|
| M1 | a finger or the primary button goes down on the row | the row is `:active`, 8 % | the row's own rule, CSS 200 ms | same | jumps |
| M2 | a touch has rested for `gtk-long-press-time` | `setup-menu`. The popover maps at the press point. The row loses `:active` and the host gets `.has-open-popup`: 8 % to 4 %. The `long-press` haptic, once | the popover has no transition. The row's CSS, 200 ms | same | jumps |
| M3 | a secondary press | `setup-menu`. The popover maps at the press point. The host gets `.has-open-popup`: 0 to 4 %. No haptic | as M2 | same | jumps |
| M4 | Menu key or Shift+F10, `menu.popup`, `popup ()` | `setup-menu`. The popover maps at the bottom start corner. The host gets `.has-open-popup`. No haptic | as M2 | same | jumps |
| M5 | the finger moves past the drag threshold before M2 | nothing in the bin. The row loses `:active` as stock | | same | same |
| M6 | the finger lifts before M2 | the row is activated as stock | | same | same |
| M7 | the finger lifts after M2 | nothing. The menu stays open | | same | same |
| M8 | the menu closes: an item is chosen, Escape, Back, a press outside, `popdown ()` | the popover unmaps. The host loses `.has-open-popup`: 4 % to 0. The focus goes back to where it was, by GTK's popover | the popover has no transition. The row's CSS, 200 ms | same | jumps |
| M9 | `menu-model` or its items change while the menu is open | the menu changes in place | GTK's `GtkPopoverMenu` | same | same |
| M10 | the bin is unmapped or leaves its row while the menu is open | the popover closes with it. The host loses the class at the popover's `unmap`, and at `unroot` the bin takes back whatever is left of its three marks | | same | same |
| M11 | any of M2 to M4 while the bin has no menu | nothing. No claim, no signal, the row behaves as stock | | same | same |

Reasons, by row:

- **Nothing announces that a menu is coming.** Between M1 and M2 the row looks like any pressed
  row. There is no ring that fills, no row that lifts or shrinks, no dimming and no tick before
  the menu. libadwaita's own context menus have none of these, and the stylesheet has no value
  for them. P18 adds none.
- **M2, the tint steps down.** The row goes from the active colour to the hover colour as the
  menu appears. Both rules are libadwaita's, and so is `$row_transition` between them
  (`_lists.scss:1`). The comment on the stylesheet's rule says what the tint is for: it shows
  which row the popover came from.
- **M2, the haptic.** The menu covers part of the row at the moment the finger learns that the
  press has turned into something else. Android fires its long-press feedback at the same
  moment. It fires for a touch only: a secondary click and a key are their own confirmation.
- **Reduced motion.** The popover has no transition to remove (`_popovers.scss` has none,
  `gtkpopover.c` animates nothing), and libadwaita's stylesheet treats no change of colour as
  motion. *Measured:* the audit's scene with the menu open renders pixel for pixel the same with
  and without reduced motion.
- **High contrast.** Nothing is added. *Measured:* between light and `hc` no pixel differs
  outside the popover's own rectangle, so the row's tint stays the stock 4 %. A list row has no
  high-contrast ring for hover or for active either. libadwaita draws one only in a
  `.navigation-sidebar` (`_sidebars.scss:179`). The rule of [refresh-view.md](refresh-view.md),
  decision 5, is about an icon that waits at `--dim-opacity`, and the bin has no such element.
- **M8, the focus.** A row that opened its menu from the keyboard has the focus again when the
  menu closes. Nothing is written for it.

## API

`PrielContextBin` is a final `GtkWidget` with the CSS name `context-bin`. It is buildable, and
its `<child>` is the `child` property. No version macro is added.

| Member | Type | Default | Meaning |
|---|---|---|---|
| property **child** | `GtkWidget`, nullable | none | the row's content. It becomes the inner bin's child |
| property **menu-model** | `GMenuModel`, nullable | none | the menu. NULL, or a model without items, means no menu: nothing opens and nothing is claimed |
| signal **setup-menu** | no parameter, no return value, `G_SIGNAL_RUN_LAST` | | emitted before every opening, from every input, while the menu is not yet visible. The handler brings the menu up to date for this row: it sets the state of the actions, or sets another `menu-model`. Not emitted while the bin has no menu |
| property **sheet** | gboolean | FALSE | whether a finger gets the menu as a sheet, see "As a sheet" |
| property **sheet-title** | string, nullable | none | the title of the sheet |
| method **add_action_group** | prefix, `GActionGroup` | | gives the row a group of actions that both forms find |
| method **popup** | | | opens the menu at the bottom start corner, as the keyboard does; as a sheet with `sheet` on, if the last press in the row was a finger's. Does nothing without a menu |
| method **popdown** | | | closes the menu. Does nothing when it is closed |

```c
PRIEL_API
G_DECLARE_FINAL_TYPE (PrielContextBin, priel_context_bin, PRIEL, CONTEXT_BIN, GtkWidget)

PRIEL_API GtkWidget  *priel_context_bin_new            (void);
PRIEL_API GtkWidget  *priel_context_bin_get_child      (PrielContextBin *self);
PRIEL_API void        priel_context_bin_set_child      (PrielContextBin *self, GtkWidget *child);
PRIEL_API GMenuModel *priel_context_bin_get_menu_model (PrielContextBin *self);
PRIEL_API void        priel_context_bin_set_menu_model (PrielContextBin *self, GMenuModel *menu_model);
PRIEL_API gboolean    priel_context_bin_get_sheet      (PrielContextBin *self);
PRIEL_API void        priel_context_bin_set_sheet      (PrielContextBin *self, gboolean sheet);
PRIEL_API const char *priel_context_bin_get_sheet_title (PrielContextBin *self);
PRIEL_API void        priel_context_bin_set_sheet_title (PrielContextBin *self, const char *title);
PRIEL_API void        priel_context_bin_add_action_group (PrielContextBin *self, const char *prefix, GActionGroup *group);
PRIEL_API void        priel_context_bin_popup          (PrielContextBin *self);
PRIEL_API void        priel_context_bin_popdown        (PrielContextBin *self);
```

The names are `GtkPopoverBin`'s, and `setup-menu` is libadwaita's name for the same moment in
`AdwSidebar` and `AdwTabView`. No `Ebb*` type, no delay and no distance is public.

Notes for the cases a table row cannot hold:

- **One popover.** The bin makes the popover when it first has a menu and keeps that one while
  it has a menu. A new model is set on it with `gtk_popover_menu_set_menu_model`, as
  `adw-sidebar.c:1164` does, so a model swapped during `setup-menu` is the one that opens.
- **No `popover` property.** `GtkPopoverBin` takes a custom popover. The bin does not, because
  its popover is the point. An app that needs another kind of popover uses GTK's widget.
- **`setup-menu` has no second emission.** libadwaita emits its signal again with NULL after the
  menu has closed, so that window-wide actions go back to the selected item. A bin sits on one
  row and its signal carries no item, so there is nothing to reset.
- **No `open` property.** The host's style class says it, and an app that must know connects to
  its own actions.
- **`menu.popup`.** The action is the inner bin's and reaches as far as the child. The bin
  installs none of its own, and it never disables GTK's: a disabled widget action would still end
  the lookup for an action of the same name further up (`gtkactionmuxer.c:848`). With `sheet` on, the content
  has a group `menu` with this one action, which comes before GTK's.
- **Actions.** The menu's items are activated from the popover, which is the inner bin's child.
  `app.` and `win.` actions are found, and so is any group on the bin, the row or the list.
- **Many rows.** A bin with a menu holds a built `GtkPopoverMenu`, as a `GtkPopoverBin` with a
  model does. A `GtkListView` recycles its rows and holds a few dozen. A `GtkListBox` holds one
  for each row.

The seam (`src/priel-context-bin-private.h`) reports the inner bin, the popover or NULL, the
host or NULL, and whether the last opening counted as a touch. It puts nothing into a state: the
states are reached through public API, and input comes from `bench/inject` as in the audit.

### Documentation paragraph

The class description, as it goes into the header:

> A bin that gives a row a context menu.
>
> `PrielContextBin` opens the menu from [property@Priel.ContextBin:menu-model] on a secondary
> click, on a long press with a finger, and on the Menu key or Shift+F10. The menu looks like the
> context menus of libadwaita's own widgets.
>
> Put the bin directly into the row, as the row's child, and add the `flush-rows` style class to
> the list, so that the row's edges open the menu too. The bin marks the row while the menu is
> open and tells assistive technology that the row has a menu.
>
> A context menu is a shortcut and never the only way to reach an action. A long press cannot be
> discovered, and not everyone can hold a finger still. Offer each item somewhere else as well:
> on the page the row opens, in a selection mode, or behind a button in the row whose action is
> `menu.popup`.
>
> Use [signal@Priel.ContextBin::setup-menu] to bring the menu up to date just before it opens.
> In a `GtkListView` this is where the menu learns which item its row shows now.
>
> To give the same row swipe actions, put a [class@Priel.SwipeBin] into the context bin and add
> its [property@Priel.SwipeBin:menu-model] to the menu.
>
> For a popover that is not a menu, use `GtkPopoverBin`.

## Accessibility

| Decision | Value | Reason |
|---|---|---|
| Role of the bin | `GTK_ACCESSIBLE_ROLE_GROUP`, no name | The swipe bin's role, and libadwaita's for a container that adds no meaning. The inner bin keeps GTK's `generic` |
| `has-popup` | TRUE on the host while the bin has a menu, reset otherwise. Without a host, on the bin | `adw-sidebar.c:1085`. It becomes `ATSPI_STATE_HAS_POPUP` |
| What a screen reader says | Orca 51.1 adds "opens popup" after the row's name at verbose speech, and nothing at brief | `speech_generator.py:1730`. The words are Orca's and come in Orca's language |
| Keyboard | Menu key and Shift+F10 on the focused row and from inside it. In the menu: arrows, Enter, Escape, mnemonics, as every `GtkPopoverMenu` | See "Input" |
| Back | with the menu open, the Back key and Alt+Left, or Alt+Right in RTL, close the menu and the page stays | Decision 7 |
| Accessible action | `menu.popup`, GTK's, exported on the inner bin's node because it is a widget action without a parameter (`gtk/a11y/gtkatspiaction.c:844`) | Nothing is added. GTK 4.24 has no field for a label here, so the path with words is the keyboard |
| Announcement | none | The focus moves into the menu, and a screen reader follows the focus |
| Without a long press | the secondary click, the keyboard, and what the documentation paragraph asks of the app | The HIG's rule: a long press is never the only way |
| Touch target | the whole row, edge to edge with `flush-rows` | |
| Reduced motion, animations off | the two columns of the motion table. Nothing differs under reduced motion | |
| High contrast | nothing added, see "Motion" | |
| RTL | the keyboard anchor is the bottom right corner and the menu grows to the left of it. At a press point the menu's top right corner is at the point. Alt+Right is Back | `halign: start` follows the direction. *Measured* for the keyboard anchor |
| Large text | the menu grows with its labels and GTK keeps it on the screen. The bin has no size of its own | |

Strings, gettext domain `priel`: none. Every label in the menu is the app's, so the app's
translation covers it. The demo's items are in [demo.md](demo.md), scene 6.

P18's a11y tests assert the role, `has-popup` on the host with a menu and its absence without
one and after the model has lost its last item, the same on the bin when it has no host, the
`menu.popup` accessible action on the inner bin, the Menu key and Shift+F10 on the focused row,
the focus back on the row after Escape, and the mirrored anchor in RTL.

## Follow-ups for other phases

These are outside this file and are in the P17 report:

- **P18, the gate line on Back.** "Alt+Left closes the menu and then reaches the navigation
  view" reads as two presses under decision 7: the first closes the menu and the page stays, the
  second goes back. The audit already asserts the first half.
- **P18, the audit.** `tests/popover-bin-audit.c` stays as it is and keeps its eleven expected
  failures. They are measured on GTK's widget, never on Priel's.
- **P18, the demo's `menu-open` state.** [demo.md](demo.md) opens row 4's menu "as by a long
  press at the middle of the row". Public API opens it at the corner only. The state takes an
  injected touch through `bench/inject`, as the audit's long press does.
- **P18, the popovers of a long list.** Scene 6 uses the message list of twelve rows. The time
  from press to menu is measured there, as demo.md says.
- **P14 or P18, form 2.** The test that a context bin around a swipe bin changes no pixel, see
  "States".
- **demo.md, the message list.** The follow-up of swipe-bin.md applies to scene 6 as well: the
  list takes `rich-list flush-rows`, and the demo's padding rule must match the direct child of
  the row only, or the content is padded twice.
- **P16 and the device review.** The menu at the finger, where the hand covers its first item
  (decision 3). Whether the 4 % tint reads on the phone's screen, also in high contrast
  (decision 12). The strength of the haptic. The mutter crash without a keyboard on the seat.
- **Concept §8.1 and block 5.** They plan a context menu holder written from scratch and predate
  `GtkPopoverBin`. The concept lives in another repository and is corrected there.
- **GTK and mutter.** Each gap of the audit is a candidate for GTK, and the crash is one for
  mutter. They go into werkstatt's log, and Pascal raises them by hand.

## Decisions for sign-off

Pascal approved these on 2026-11-25 by delegation, as recommended. The approval is provisional
until the device review.

1. Outcome B: a thin `PrielContextBin`. The alternative is outcome A, a documentation page and a
   demo scene, with each app wiring the row itself.
2. The bin holds one `GtkPopoverBin` and uses its gestures, its shortcut, its action and its
   placement. No GTK or libadwaita minimum changes.
3. The menu is libadwaita's context menu: no arrow, start-aligned, at the press point for a
   pointer and for a finger, at the bottom start corner from the keyboard. The alternative for a
   finger is the row's corner, where the hand covers nothing. It is what Material does, and it
   would differ from every libadwaita widget.
4. Host pattern: the list class `flush-rows`, the padding back on the child. With swipe actions:
   row, context bin, swipe bin, content.
5. Pressed appearance: the row's own `:active` while the finger is down, `.has-open-popup` while
   the menu is open, on the stylesheet's 200 ms. Nothing announces that a menu is coming.
6. The long press takes `gtk-long-press-time` unscaled, and movement past the drag threshold
   cancels it. Both are `GtkPopoverBin`'s, and Priel writes no number.
7. One Back, one level. With the menu open, the Back key and Alt+Left close the menu and the
   page stays, as Escape does and as Back does on Android. The alternative closes the menu and
   goes back in one press, which takes two steps for one key.
8. `setup-menu` has no parameter and is emitted before every opening. It is not emitted again
   after the menu has closed.
9. One `long-press` haptic when a touch opens the menu. None for a pointer or a key.
10. The bin marks its host row with a style class, an accessible property and a shortcut, and
    takes all three back. It touches nothing else that it does not own.
11. No menu means no claim: with the model unset or empty the row behaves as if it had no bin.
12. High contrast and reduced motion add nothing. The alternative under high contrast is the
    1 px inset ring libadwaita draws for sidebar rows, which no list row has for any state.
13. The bin has no string and announces nothing.
14. `popup ()` and `popdown ()` are public, and there is no `popover` property.
15. The setup moment is `notify::pointing-to` on the closed popover. It depends on the order of
    two calls inside `GtkPopoverBin`, a test pins it, and a hook in GTK would replace it.
16. The menu stays a popover in a narrow window (2026-12-24, orchestrating session, by delegation
    per 0008, for #20). A `PrielMenuSheet` there would cost what the bin is for: the menu beside the
    row it belongs to. It could not find the row's own actions either, because only GTK's popover
    can ask the widgets above it, so every row would have to hand over its action groups. And
    every row would need the breakpoint's setter. An app whose menu is too long for a popover
    presents a `PrielMenuSheet` itself, as Files does. To be opened again when an app has a row
    menu that does not fit.
    **Opened again 2026-12-25 (#51):** four apps want the sheet, each for a menu by long press. It is
    now a choice of the app, `sheet`, and the default stays the popover. Two of the three reasons were
    about cost and are gone: the app hands over a group once and in place of GTK's call, and a list
    binds one property. The first one holds, the menu is no longer beside its row; the title and the
    tint of the row stand in for that.
    **Device review, 2026-12-26 (Pascal):** undecided between the two, both good and useful. So both stay.

For the device review, on decision 3: a finger at the press point covers the menu's first item
until it lifts. libadwaita accepts that for its tabs and its sidebar. If it reads badly on the
phone, the touch anchor is the one thing to move, and the pointer keeps the press point.

Signed off: 2026-11-25 (Pascal, by delegation: as recommended; provisional until the device review)
