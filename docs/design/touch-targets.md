# Buttons in a header bar for a finger, specified

A style class, `.priel-touch`, that gives the buttons in a header bar 44 px for a finger and changes
nothing of what they look like. Asked for in #50, by the session that builds GNOME's apps for a phone:
each of them had its own CSS for it, with buttons of 34, 38 and 48 px and bars of as many heights.

Written 2026-12-25 by the orchestrating session. Values from
[adwaita-vocabulary.md](adwaita-vocabulary.md), "Touch targets (read for #50)". *Measured* means under
`dev/headless-run` with GTK 4.24.2 and libadwaita 1.10.0.

**Kind:** upstream candidate. libadwaita has no touch target at all.

## The class

`.priel-touch` goes on a widget **around** the header bar, and is there in a narrow window only. The app
gives it to the widget from the start and takes it away with a breakpoint for a **wide** window. The
other way round GTK logs "Trying to measure GtkImage … for width of 20" once, when the app starts in a
narrow window: the class then comes in the middle of the first allocation, and the bar still has the
sizes from before (*measured*; a later change of width is quiet both ways).

A setter for `css-classes` replaces all classes of the widget, so the right one has none of its own: an
`AdwNavigationView`, not an `AdwToolbarView`, which has `undershoot-top`. In a UI file the setter needs a
name, any that is no style class, such as `wide`: an empty one is documented as "nothing" and fails for
`css-classes` (`adw-breakpoint.c:1411-1414` starts the value with the fundamental type).

A bar with the class in it needs no other class on the buttons. A popover that opens from the bar and a
dialog are not touched.

Priel's widgets load the class with them. An app that has the bar on screen before its first widget of
Priel calls `priel_init ()` in `startup`.

## Geometry

| What | Value | Reason |
|---|---|---|
| target of a button | 44 px high; as wide as it looks and 10 px more, so 44 px for an icon | iOS's 44 pt. Priel's own controls have 48 px, which a bar of 46 px has no room for |
| what the eye sees | the stock button, pixel by pixel: 34 px, its colours, its radius, its rings | The class is for the finger only |
| how | `border: 5px solid transparent` with `background-clip: padding-box`, and a radius of 14 px, which leaves 9 px inside of the border | The border is part of what GTK picks |
| height of the bar | unchanged, 46 or 47 px | `margin: -5px` above and below, which the 6 px padding of the bar has room for |
| between two buttons | 10 px instead of 6 px, and 2 px more at the ends of the bar | `margin: -3px` at the sides: the targets touch and do not overlap. With -5 px everything would stay in place, and each button would take 4 px from the one before it |
| the title | 4 px less for each button | follows from the row above |
| focus ring | where it was: `outline-offset` less 5 px. A filled button has it outside | *measured* equal |
| a menu button | -5 px around its button and 2 px around itself | it can be filled itself, and would grow by 4 px |
| joined buttons (`.linked`, `AdwSplitButton`) | 44 px high; wider by 5 px on the two free ends only | Between them there is nothing to give away. The parts of a split button stay narrow, 29 px for the arrow |
| circular buttons | radius 9999 px | as before |
| the window's buttons | as the others | |

## States

Every state comes from the theme. `tests/touch-targets.c` holds each kind of button against the same
button in a stock bar: the target, the height of the bar and the picture, at rest and with the focus,
left to right and right to left, with normal and high contrast.

## Where it does not look like the stock button

The focus ring of **joined** buttons keeps 5 px clear of the inner edge, since an outline has one
distance for all four sides. A ring is for a keyboard, and the class is for a narrow window.

## A bug in GTK that shapes this

GTK takes the width of the top border off the *horizontal* radius of a corner, and that of the side
border off the vertical one (`gtk/gtkcssboxesimplprivate.h:401-421` hands `top, left` to a function that
takes `width, height`; still so on `main`, 2026-12-25). With 5 px above and none at the side the corner
comes out as 4 by 14 px. So a round corner here always has the same border on both sides.

## Not in it

- Buttons in a `GtkSearchBar`, in a toolbar at the bottom and in an app's own bar: nobody asked yet.
- Drop-downs and entries joined with buttons keep their 34 px.
- Header bars in a dialog, those of Priel's own sheets included, unless the dialog has the class.

## Decisions

1. The class has Priel's prefix, as `.priel-tile` has: it is not one of Adwaita's.
2. The app says when, not the library. The apps know their breakpoint, and a class that watched the
   window itself would need a widget.
3. 44 px and room between the buttons, not 40 px with everything in its place. For the device review.

Signed off: 2026-12-25 (orchestrating session, by delegation per 0008; provisional until the device review)
