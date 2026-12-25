# `PrielMenuSheet`, specified

A menu as a bottom sheet with rows for a thumb, for windows too narrow for a popover. The code
chooses nothing that is not written here. A gap here means stop and report.

Written 2026-12-24 by the orchestrating session (Opus 5.6) for issue #20, from two sheets that apps
built for themselves, in Files and in Web (both GPL, read for their behaviour, nothing copied), and
from GTK's rules for menus (`gtkmenutrackeritem.c`, `d706775788`). Values are in
[adwaita-vocabulary.md](adwaita-vocabulary.md), section "Menu sheet (read for #20)" unless another is
named. *Measured* means the built widget under `dev/headless-run` with GTK 4.24.2 and libadwaita
1.10.0, font Adwaita Sans 11.

## The widget in one paragraph

An `AdwDialog` that shows a `GMenuModel`. Each section is a boxed list, each item a row, each submenu
a page of its own. A row runs its action and closes the sheet. Shortcuts are not shown, because a
phone has no keys to press them.

## What it is and is not

| Decision | Reason |
|---|---|
| A dialog that the app presents, not a button that decides by itself | Files opens the same menu from a button and from a file, Web from a button and from a link. What they share is the sheet. An app has its breakpoint already and knows which of its buttons opens what |
| `AdwDialog`, not `AdwBottomSheet` | it is presented on any widget, brings Escape, the way back for the focus and the swipe down, and floats by itself when the window is wide |
| The menu stays a `GMenuModel` | one model serves the popover in a wide window and the sheet in a narrow one |
| `PrielContextBin` uses it for a finger when the app says so | `sheet`, for a narrow window (#51). Its actions are those the bin was given ([context-bin.md](context-bin.md), "As a sheet") |

## Rows

| Item | Row |
|---|---|
| with an action | an `AdwActionRow`. Its title is the label with its mnemonic |
| `icon`, or else `verb-icon` | the icon before the title |
| action with a boolean state, no target | a check mark before the title, on while the state is TRUE |
| action with a state, and a target | a radio mark before the title, on while the state equals the target |
| submenu | an arrow at the end. The row pushes a page with the submenu's label as title |
| section with a label | the label as heading over its list |
| `custom` | the widget the app gave for that name with `priel_menu_sheet_set_custom_child ()`, as in `GtkPopoverMenu`. Without one there is no row |
| `action-namespace` on a section or submenu | put before the action names inside it |

- **A label is text,** never markup: "Safety & Rights" and "<b>" show as written. `GtkPopoverMenu` reads
  an attribute `use-markup`; the sheet does not.
- **`hidden-when`** is GTK's: `action-missing` hides a row without its action, `action-disabled` also
  one whose action is disabled. A submenu that names no action counts as one without its action.
- **Disabled** actions, and actions nobody has, make the row insensitive, as in a popover menu.
- **A list without a visible row** takes no room.
- **The menu is live.** A change of the model, or an action that appears, goes, changes its state or
  is enabled, shows in the open sheet. A submenu's page stays open.

## Where the actions come from

GTK has no public call that tells a widget whether a named action is enabled or what state it has;
the action muxer is private. So the sheet asks the `GActionGroup` itself:

1. a group the app gave with `priel_menu_sheet_add_action_group ()`,
2. for `win`, the window the sheet is shown in, or the one it is transient for,
3. for `app`, `g_application_get_default ()`.

A widget's class actions (`gtk_widget_class_install_action`) are in none of these. The documentation
says so.

## Running an action

The row is remembered, the sheet closes, and `AdwDialog::closed` runs the action. By then the focus is
back where it was, so an action that moves the focus wins, and one that opens another dialog finds the
first one leaving. *Measured* ("Chip and pane"): `closed` comes as the animation begins, so nothing
waits for the sheet to be gone.

If the app keeps the sheet open (`can-close` is FALSE), the row's action is dropped. What closes the
sheet later does not run it.

## Geometry

| Part | Value |
|---|---|
| row | an `AdwActionRow`, 50 px |
| width | 360 px, the about dialog's |
| lists apart | 12 px. `AdwPreferencesPage` has 24 px between its groups, which are topics with headings; the sections of a menu are one topic |
| margins | 12 px at the sides and 24 px below, `AdwPreferencesPage`'s; 6 px above, since the header bar has its own padding |
| height | that of the page that is shown, also when it changes, up to the sheet's limit, then it scrolls. It glides there while the page slides in, as in the pane ([adaptive-pane.md](adaptive-pane.md), "Geometry") |

A swipe on the content scrolls it, and at its top a swipe down closes the sheet, as in the pane
([adaptive-pane.md](adaptive-pane.md), "Geometry").

## Focus and keys

| | |
|---|---|
| Opening | the first row that can be used has the focus, not the close button |
| Up, Down | the rows, across the lists |
| Escape | on a submenu's page back to the menu, otherwise closes the sheet (`AdwNavigationView`, `AdwDialog`) |
| Return, Space | runs the row |

## Accessibility

- The box around the lists has the role `MENU`, named by the page's title. A list is a `GROUP`, named
  by its heading.
- A row is a `MENU_ITEM`, `MENU_ITEM_CHECKBOX` or `MENU_ITEM_RADIO`, the last two with the state
  `CHECKED`. A submenu's row has `HAS_POPUP`.
- The marks before the title are presentational.

## API

| Element | Type | Default | Meaning |
|---|---|---|---|
| property **menu-model** | `GMenuModel`, nullable | none | the menu |
| property **title** (`AdwDialog`) | string | "Menu", translated | what the menu is about, such as the name of the file |

```c
PRIEL_API AdwDialog  *priel_menu_sheet_new              (GMenuModel *menu_model);
PRIEL_API GMenuModel *priel_menu_sheet_get_menu_model   (PrielMenuSheet *self);
PRIEL_API void        priel_menu_sheet_set_menu_model   (PrielMenuSheet *self, GMenuModel *menu_model);
PRIEL_API void        priel_menu_sheet_add_action_group (PrielMenuSheet *self, const char *prefix, GActionGroup *group);
PRIEL_API void        priel_menu_sheet_set_custom_child (PrielMenuSheet *self, const char *id, GtkWidget *child);
```

## CSS

No node and no rule of its own. Everything in it is stock.
