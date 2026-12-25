# `PrielSectionSheet`, specified

The sections of a long list as keys for a thumb, to go to one of them at once. The code chooses
nothing that is not written here. A gap here means stop and report.

Written 2026-12-24 by the orchestrating session (Opus 5.6) for issue #42, from the sheet that two
apps have, Contacts and Calls (GPL, read for its behaviour, nothing copied). Values are in
[adwaita-vocabulary.md](adwaita-vocabulary.md), section "Section sheet (read for #42)". *Measured*
means the built widget under `dev/headless-run` with GTK 4.24.2 and libadwaita 1.10.0, font Adwaita
Sans 11.

## The widget in one paragraph

An `AdwDialog` with one button per section of the list in a [`PrielPinnedHeader`](pinned-header.md). A
key closes the sheet and scrolls the list to its section, with the header at the top.

## What it is and is not

| Decision | Reason |
|---|---|
| A dialog that the app presents | the button in a header is the app's, like the header. The sheet brings the swipe down, Escape and the way back for the focus, and floats by itself when the window is wide |
| It takes the `PrielPinnedHeader`, not a model | the sections, the one that is at the top and the jump all come from there. With a model the app would have to do the jump |
| The text of a key is a `GtkExpression` | GTK's own way to get a string from an item (`GtkDropDown`, `GtkStringSorter`). A property is enough in most lists, a function goes in as a closure, and it works in a `.ui` file and in every language binding |
| Keys, not a strip at the edge | a strip gives each of 26 letters about 20 px on a phone. The demo's strip stays as it is: it is dragged, not tapped |
| No key for a letter without a section | there is nothing to go to. The keys are the sections, which need not be letters |

## Keys

- The order is the list's. A section whose text is empty, or that the expression has nothing for, has
  no key.
- The text is text, never markup. It is cut with an ellipsis after 15 characters' width. From right to
  left `AdwWrapBox` puts a child that is wider than the line out of sight (upstream log, A13);
  *measured*, 15 characters fit into 336 px up to 200 % text.
- The sheet is live: rows that come and go, another model and another list show in the open sheet. A
  key that has the focus keeps it if its section is still there.

## A choice

1. The first item of the section is remembered, not its position, and the sheet closes.
2. `AdwDialog::closed` looks for the item. If rows came or went meanwhile it is found where it is now;
   if it is gone nothing happens.
3. The row gets the focus, and after that `priel_pinned_header_scroll_to_section ()` puts the header at
   the top. In the other order the focus would bring the row to the edge of the view.

Without the new focus the next arrow key would take the list back to where it was, since GTK's list
goes where its focus is. The selection does not change.

If the app keeps the sheet open (`can-close` is FALSE), the choice is dropped.

## Geometry

| Part | Value |
|---|---|
| width | 360 px, as `PrielMenuSheet` |
| key | at least 48 × 48 px, the size of a touch target; *measured* 50 × 48 px for a letter, since a text button has 17 px at each side |
| between keys | 6 px in both directions |
| margins | 12 px at the sides, 6 px above and 24 px below, as `PrielMenuSheet` |
| in a line | six letters at 360 px |
| height | that of the keys, up to the sheet's limit, then it scrolls |

A swipe on the content scrolls it, and at its top a swipe down closes the sheet, as in the pane
([adaptive-pane.md](adaptive-pane.md), "Geometry").

## Focus and keys

| | |
|---|---|
| Opening | the key of the section at the top of the list has the focus |
| Arrows, Tab | the keys, as in any box of buttons |
| Return, Space | goes to the section |
| Escape | closes the sheet, and nothing moves |

## Accessibility

The dialog has its title as name, the keys are buttons with their text. The focus on the first row
of the section tells a screen reader where the list went.

## API

| Element | Type | Default | Meaning |
|---|---|---|---|
| property **pinned-header** | `PrielPinnedHeader`, nullable | none | the header of the list |
| property **expression** | `GtkExpression`, nullable | none | makes a string from the first item of a section |
| property **title** (`AdwDialog`) | string | "Jump To", translated | |

```c
PRIEL_API AdwDialog         *priel_section_sheet_new               (PrielPinnedHeader *pinned_header, GtkExpression *expression);
PRIEL_API PrielPinnedHeader *priel_section_sheet_get_pinned_header (PrielSectionSheet *self);
PRIEL_API void               priel_section_sheet_set_pinned_header (PrielSectionSheet *self, PrielPinnedHeader *pinned_header);
PRIEL_API GtkExpression     *priel_section_sheet_get_expression    (PrielSectionSheet *self);
PRIEL_API void               priel_section_sheet_set_expression    (PrielSectionSheet *self, GtkExpression *expression);
```

`new` takes the expression over, as `gtk_drop_down_new` does.

## CSS

No node and no rule of its own. Everything in it is stock.
