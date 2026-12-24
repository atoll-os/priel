# `PrielTimePicker`, specified

A time of the day or a length of time, set by rolling its numbers, by arrows or by typing. The
code chooses nothing that is not written here. A gap here means stop and report.

Written 2026-12-23 by the orchestrating session (Opus 5.6) for phases P101 and P102 and issue #22,
from libadwaita's own plan for this widget ([libadwaita#1001][plan]), GNOME Settings' time editor
(`panels/common/cc-timelike-*`, `cc-time-editor.*`, `cc-duration-editor.blp` on `main`, read for
its values and behaviour; it is partly GPL-3.0-or-later, so nothing is copied) and what Clocks
needs (the first comment on #22). Values are in [adwaita-vocabulary.md](adwaita-vocabulary.md),
section "Time picker (read for P101)" unless another is named. *Measured* means the built widget
under `dev/headless-run` with GTK 4.24.2 and libadwaita 1.10.0, font Adwaita Sans 11.

[plan]: https://gitlab.gnome.org/GNOME/libadwaita/-/issues/1001

**Kind:** upstream candidate (decision 0009, M2) with an end: when libadwaita ships its picker, the
apps change to it, see "Retirement".

## The widget in one paragraph

One text field holds the whole time in large digits, `19∶06`. An arrow stands above and below each
number. A finger or the pointer rolls a number through the field as if it were printed on a drum,
and a tap selects it for typing. The twelve-hour clock has AM and PM in a flat vertical toggle group
beside the field. A duration goes up to 99 hours, and its seconds can be shown.

## What it is in HIG terms

The HIG has no time picker. Its nearest pattern is the spin button, and libadwaita#1001 plans the
picker as what GNOME Settings has: one shared field, arrows, a flat toggle group for AM and PM, and
seconds and hours that can be left out. This is that picker. New is the drag on a number, which
Settings does not have and a thumb misses first.

A wheel that shows the neighbouring numbers was not built. It is the usual form on phones, but it
takes more height and would be a second look beside the one libadwaita plans.

## Geometry

*Measured* natural sizes in px; "least" is the smallest width the widget takes.

| Text | 24 hours | 12 hours | duration with seconds | height |
|---|---|---|---|---|
| 1.0 | 138 | 191 | 203 | 132 |
| 1.5 | 198 | 263 | 295 | 158 |
| 2.0 | 257 | 335 | 386, shrinks to 336 | 184 |

- **The digits** are 32 pt at weight 300 with tabular figures, and grow with the text. Between them
  stands U+2236 RATIO, which sits at the height of the digits; a colon sits on the baseline.
- **Large text never pushes the picker out of a phone.** When there is less than the natural width,
  all numbers shrink by one common scale, down to their size at 100 % text. So the least width at any
  text size is the natural width at 100 %, plus the padding and the toggle group.
- **The field** has the entry's own padding, radius and tint. It is as wide as its numbers.
- **The arrows** are 34 px flat circular buttons, centred over the digits they change, 6 px from the
  field. The toggle group stands 6 px beside the field, centred to its height.
- **Right to left,** the hours still come first and the numbers read from left to right, as a time
  does in Arabic and Hebrew. Only the toggle group changes its side.

## Values

`seconds` counts from midnight, or is the length of the duration.

- **A time** is 0:00:00 to 23:59:59. Every number goes round, and none carries: from 59 minutes the
  next is 0, and the hour stays. Settings and GTK's wrapping spin button do the same.
- **A duration** is 0 to 99:59:59. Minutes and seconds go round; the hours end at 0 and at 99.
- **Seconds that are not shown are kept.** The picker never rounds what the app put in.
- **Twelve hours:** 12 AM is 0:00 and 12 PM is 12:00. AM and PM change only by their own buttons:
  rolling from 11 to 12 stays in the same half of the day.
- **The clock is the app's to choose** with `twelve-hour`. Clocks reads it from the portal, and an app
  without a settings portal has another source. The picker does not guess.
- `notify::seconds` is emitted for every step, every number a roll passes and every digit typed. The
  value is always current; nothing waits for the focus to leave. A value set by the app is shown at
  once, without a motion, and notified once. A handler may set another value; a roll ends there.

## Typing

A focused number is selected as a whole, so the first digit replaces it.

| Digit | Result |
|---|---|
| the first, and a second one could follow (0, 1, 2 for 24 hours) | it is the number, and the next digit completes it |
| the first, and none could follow (7) | it is the number, and the focus goes on |
| the second, in range | the number is complete, and the focus goes on |
| the second, out of range (24, 13 for 12 hours) | refused with the error bell; the first stands and waits |
| 0 as the first of twelve hours | shown, but not a value until the second digit |
| `:` | the focus goes on |
| BackSpace after the first digit | the number from before comes back |
| any other character | the error bell |

- The last number keeps the focus, and the next digit starts it again.
- **Minutes and seconds of a duration take 0 to 99** while typed: 90 minutes become 1:30, added to the
  hours that are there. Past 99:59:59 the value stops there.
- Digits of every script count (`g_unichar_digit_value`).
- **The on-screen keyboard comes with a tap and not with the focus.** A dialog that opens focuses its
  first widget, and GTK switches an input method on with the focus, which a phone answers with a
  keyboard over half the dialog. So the picker switches it on only for a tap. It then stays from one
  number to the next, and leaves with the focus. Its purpose is `DIGITS`. It is told where the number
  is (`gtk_im_context_set_cursor_location ()`), before the keyboard opens, for the next number and when
  the page scrolls, so the shell can keep the keyboard off it. A hardware keyboard types
  into a focused number either way.

## Keys

| Key | What happens |
|---|---|
| Up, Down | one more, one less |
| Page Up, Page Down | ten more, ten less |
| Home, End | the smallest number, the largest |
| Left, Right | the number beside, in every language; at the ends the key passes |
| Tab | the numbers, then AM and PM, then out |
| Enter | passes, or with `activates-default` activates the default widget, as in a `GtkEntry` |
| Escape, anything with Ctrl, Alt or Super | passes, for the dialog |
| BackSpace | see "Typing" |

**Enter and a dialog's default button.** An `AdwDialog` passes Enter to the default widget of the window
and not to its own, so its button hears the key only from a widget that asks for it (vocabulary, "Chip
and pane"). Entries have `activates-default` for that, and so has the picker, off by default like
theirs, because a dialog may ask for more than the time (#36). It is a key binding of the picker, so AM
and PM keep their own Enter. In a `GtkWindow` with a default widget the key arrives without it.

The arrows take no focus: Up and Down do the same. A step that a duration's end refuses rings the
error bell.

## The roll

- **A press on a number is the number's,** as a press on a `GtkScale`'s slider is the scale's: a drag that
  begins there never scrolls the page or moves the sheet around it. The page scrolls from anywhere
  beside the numbers.
- **The digits follow the finger one to one** after GTK's drag threshold, from where they are and
  without a jump. Up is more. The number nearest to the middle of the field is the value.
- **A flick coasts and comes to rest on a number.** The coast is the scroll view's fling; the distance
  is stretched or shortened to the nearest number.
- **At an end of the hours of a duration** the finger pulls the scroll view's band, and a flick stops
  there. No number stands past the end.
- **A press on a coasting number stops it** and is no tap. The digits settle on the nearest number
  when the finger lifts.
- **A tap** focuses the number and opens the keyboard.
- **The wheel** changes a number only while that number has the focus, so a wheel that scrolls the
  page changes nothing on its way.
- **An arrow** steps once on a click. Held, it repeats after GTK's long press, every 50 ms.
- **Haptics:** `EBB_HAPTIC_SELECTION` for each number a finger rolls past, by touch only
  ([haptics.md](../haptics.md)).

## Motion

| Trigger | Property | From → to | Driver | Clamp | Reduced motion | Animations off |
|---|---|---|---|---|---|---|
| the finger rolls | the digits' offset | with the finger | the finger; past an end `ebb_rubber_band (0.55 × x, 1 / d)`, d one number's height | – | same | same |
| a flick, 50 px/s or more | the digits' offset | where it was let go → a number | `EbbFling`, the scroll preset | the end of the range | jumps to that number | the same |
| let go, slower or past an end | the digits' offset | where it was let go → the nearest number | `AdwSpringAnimation` (1, 1, 1000) with the finger's velocity, past an end with none | yes | jumps | jumps |
| an arrow, a key, a digit, the app | the number | old → new | none | – | same | same |
| the focus arrives or leaves | the field's ring | none ↔ ring | the entry's CSS transition, 200 ms | – | runs | jumps |

The settling spring clamps because past the number there is another one, and showing it for a moment
would look like a change.

## States

Each has a reference built from stock widgets in `tests/reftests/time-picker/`, written by
`gen-ref.py` there, and is compared exactly at 360 × 180 in light, dark, `hc`, `hc-dark` and RTL.

| State | Shows |
|---|---|
| `time` | 19∶06, no focus |
| `twelve-hour` | 07∶06 with PM active |
| `duration` | 01∶30∶00 |
| `focused` | 19∶06, the minutes selected and the field with the entry's ring |

Large text is a measuring test against the geometry table. Hover and press are the stock buttons'.

## CSS nodes and stylesheet

```
time-picker
├── entry
│   ├── time-column
│   │   ╰── selection
│   ┊
├── button.circular.flat        two for each column
┊
╰── toggle-group.flat.vertical  only in the twelve-hour clock
```

```css
time-column { font-size: 32pt; font-weight: 300; }
```

The field is the stock entry node, and the selected number is the stock text selection in a focused
field (`selection:focus-within`, 30 % of the accent). High contrast needs no rule: the entry brings
its border.

## API shape

Not an API promise before v1's API gate.

| Member | Meaning |
|---|---|
| `seconds` | the value, read and write, 0 to 359999, notified for every change |
| `mode` | `TIME` or `DURATION`, default `TIME` |
| `show-seconds` | whether the third number is there, default FALSE |
| `twelve-hour` | the twelve-hour clock with AM and PM, default FALSE, without effect on a duration |
| `activates-default` | whether Enter activates the dialog's or the window's default widget, default FALSE |

There is no signal of its own. `minute-step` was asked for as a possibility and not needed.

## Strings

Domain `priel`: "Hours", "Minutes", "Seconds", "Time", "Duration", "AM", "PM", and "Increase" and
"Decrease" with each unit as whole strings, because a language may inflect them. AM and PM come from
the locale (`%p`); the two strings are for the locales that have none, such as German.

## Accessibility

- **Roles.** The picker is a `GROUP` named "Time" or "Duration". Each number is a `SPIN_BUTTON` with
  its name, its value and its limits, and `GtkAccessibleRange`, so assistive technology can set it.
- **Focus order.** The numbers, then AM and PM.
- **Without a gesture,** arrows, keys and typing reach every value.
- **Reduced motion.** See "Motion".
- **Large text.** See "Geometry".

## Findings

1. **Tabular figures do not arrive by CSS.** `font-variant-numeric` stays with GTK's own text widgets;
   a widget's Pango layout has to carry the `tnum` feature itself. Without it a 1 is narrower and the
   digits move while they roll.
2. **A `GtkBox` shrinks its children unevenly,** so one number would be larger than the next. The field
   has a layout of its own with one scale.
3. **A horizontal swipe that starts on a number turns no page,** because the press is claimed before the
   direction is known. The slider of a `GtkScale` in a carousel has the same limit.
4. **34 px arrows** are the stock size and small for a thumb. The number between them is the larger
   target and does the same. For the device review.

## Follow-ups

- **Device review.** The roll's feel, finding 4, and the on-screen keyboard on Phosh, which this file
  takes from GTK's source and not from a device.
- **A row** for settings pages is part of libadwaita's plan and not built: no app asked for one.
- **The date picker** of P101 is not specified. `GtkCalendar` covers what the apps have now.

## Decisions for sign-off

1. **libadwaita's planned look with a drag added.** The alternatives were a wheel, and waiting.
2. **The minutes do not carry into the hour,** and 11 to 12 stays in its half of the day.
3. **A press on a number belongs to the number.** The alternative, waiting for the direction, loses
   every vertical drag to the scroller around it, whose gesture sees the touch first.
4. **The on-screen keyboard waits for a tap.**
5. **The app chooses the clock.** The alternative is reading the portal, which would make the widget
   depend on a service.
6. **No signal but `notify::seconds`.**

## Retirement

When a libadwaita release has the picker of #1001, Priel's is deprecated in the next release and
removed in the one after. `seconds` and the two modes are what an app has to map. The drag, the
typing of 90 minutes and the keyboard that waits for a tap are what we can offer upstream.

Signed off: 2026-12-23. The look (decision 1) by Pascal; the rest by the orchestrating session, by
delegation per 0008, open to the device review.
