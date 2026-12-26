# G1: the device session

Prepared 2026-12-23 for Pascal, about 30 minutes on the OnePlus 6T. One session answers P16, P23,
P58, P60, P66 and P98. Say or write what you feel, in any words ("zu träge", "hakelig"); an agent
copies the sentences here as they are and turns them into defects. Nobody else fills in a verdict.

Part 9 was added on 2026-12-24 for what 0.0.5 to 0.0.7 brought. It takes ten minutes more.

## Before

- Build and copy: `dev/device.md`, sections 2 and 4. Program: `priel/build-device/demo/priel-demo`.
- Built from commit: ____
- Settings, Sound, Sound mode **Vibrate**. In "Mute" the phone plays none of the haptics.
- One finger, no mouse. In the demo's Preferences, leave "Drag with Mouse" off.

## The session

Each part is one app of the demo. "Decides" marks a question whose answer changes code.

### 1. Contacts, scrolling (P98)

Scroll the long list slowly, then flick it hard, several times, up and down.

- Does the list still jump while it coasts?
- Flick, and at the end of the list flick back while it is still bouncing. Does it follow at once?

Words:

### 2. Contacts, swiping a row (P16)

Swipe a contact right (call) and left (delete, then Undo). Once slowly past the point where it
arms, once as a flick, once halfway and back.

- **Decides 0001:** the row takes the swipe everywhere but in the 32 px at the leading edge, where
  the page goes back. Did a swipe ever do the other thing?
- Do you feel one tick when it arms and a different one when it commits?
- Then Messages: swipe a conversation right (read). **Decides the icon:** Adwaita draws the "read"
  envelope half transparent, so the armed icon looks almost like the resting one. Do you see when it
  is armed?

Words:

### 3. Contacts, pulling to refresh (P23)

Pull the list down from its top: a little and let go, then until it ticks and let go.

- **Decides 144 px:** the pull arms after 144 px of finger. Too far, too near, right?
- Does the end of the list feel like the same material as its top?

Words:

### 4. Contacts, menu and selection (P23, P66)

Press and hold a contact: its menu opens. Choose Select. Then press and hold another row and drag
down, and back up.

- **Decides the spec:** dragging back unselects the rows again. The signed spec says it should not.
  Which one is right?
- Is the menu where you expect it?

Words:

### 5. Contacts, pages and headers (P66)

Swipe sideways between Favourites and Recent. Swipe sideways on a row of All. Watch the letter
headers while scrolling, and slide along the A to Z strip.

- Does a sideways swipe ever turn the page when you meant the row, or the other way round?

Words:

### 6. Photos, the viewer (P58)

Open a photo, page, pinch, double tap, move the zoomed picture, drag it down to close.

- **Decides 144 px:** the drag that closes. Too far, too near, right?
- **Decides 2.5 times:** the double tap. Too much, too little?
- Can your thumb hit the two zoom buttons (34 px)?
- Is the haptic at the zoom limit good or too much?

Words:

### 7. Messages, the sidebar (P60)

Tap the sidebar button. Close it by swiping. Then swipe in from the left edge, quickly, and once
with the finger resting on the edge for a moment first.

- On this phone the quick edge swipe goes back and the rested one opens the sidebar. Usable, or
  should the sidebar have no gesture here?

Words:

### 8. The rest of P66

- Clock (all its pages) and Settings: anything that feels unlike the other apps?
- `priel-long-press-demo`: hold the key that has a second action.
- `priel-text-guard-demo`: scroll with a finger that starts on text, then select a word.
  Both programs are in `priel/build-device/demo/prototypes/`.

Words:

### 9. Clock, Places and Menu sheet (new since 0.0.4)

- **Clock,** a new alarm: roll the hours slowly, then with a flick. Does it stop where you want it?
  Is the tick for each number good or too much?
- Tap a number. The keyboard opens only now. Can you see the number while you type?
- Can your thumb hit the arrows (34 px)?
- **Places:** the button at the top opens a sheet. The keyboard stays closed until you tap the search.
  Right, or would you rather type at once? Swipe the sheet down to close it.
- **Menu sheet:** open the menu, go into the submenu and back. Does the change of height feel calm?
- **Decides the handle:** a sheet has none to pull. Did you find out by yourself that it can be swiped
  away?
- **Contacts,** press and hold a contact: the menu is now a sheet at the bottom, with the name as its title.
  **Decides #51:** better than the small menu at the finger, or not?
- **Header bars:** the buttons take a finger up to the edge of the bar, and look as before
  ([touch-targets.md](../design/touch-targets.md)). Is it easier to hit them? Is the room between two of them right?

Words, 2026-12-24, demo 0.0.7:

- **Menu sheet:** „wenn ich in menüblat auf teilen gehe, verkleindert sich das bottom sheet ruckartig“.
  Fixed the same day: the height glides along with the page ([adaptive-pane.md](../design/adaptive-pane.md),
  "Geometry"). To be looked at again.
- **Places:** „in Orte kann ich scrollen“. It scrolled because the demo gave its list a fixed 320 px, against
  the spec; a swipe down on the list therefore scrolled and did not close the sheet. The list now sets the
  height, and where all of it is in view the swipe closes.
- **Clock:** „das setzen einer uhrzeit fühlt sich gut an“. Whether the number stays in view over the keyboard
  is still to be asked.

Words, 2026-12-25, demo of `98fb6f3` (after 0.0.8):

- **Places:** „Bei Orte war alles okay denke ich, wenn ich aber jetzt bis zum ende n orte scrolle, dann schließt das
  die bottombar nicht mehr, beim scrollen sollte das natürlich wie aktuell nicht passieren“. On the 6T the
  twelve places do not quite fit, so the list scrolls, and no swipe on it closed the sheet, not even at the
  top. Fixed the same day: at the top a swipe down closes ([adaptive-pane.md](../design/adaptive-pane.md),
  "Geometry"). To be looked at again.
- **Menu sheet** and the letters in **Contacts:** not judged yet. The phone hung as he opened Contacts. That was
  not the demo: a test of the hardware video encoder ran at the same time and blocked the storage, a known
  fault of the phone's kernel (linux-fajita #26).

Words, 2026-12-26, demo 0.0.9, asked about the menu of a long press, the letters in Contacts, Places, "Teilen" in the
menu sheet, the buttons of a header bar and the number over the keyboard in the clock:

- „Fühlt sich alles gut an, ob bei 1. das Blatt besser ist als das Menü am Finger da bin ich unentschlossen, ich kann
  mir beides gut und nützlich vorstellen“. So the sheet for a long press stays a choice of the app, and the popover
  the default ([context-bin.md](../design/context-bin.md), decision 16). The rest is accepted as it is.

### 10. Side by side

Open the system's Dialer, Contacts, Files and Software and do the same gesture there. Anything that
is better in the system app is the finding that matters most.

Words:

## Verdicts

Accepted, accepted with defects, or rejected. Pascal's words decide.

| Phase | Block | Verdict | Defects |
|---|---|---|---|
| P98 | the list no longer jumps | | |
| P16 | swipe row, with decision 0001's rule 2 | | |
| P23 | pull to refresh, context menu, the demo | | |
| P66 | pages (A8) | | |
| P66 | selection mode (A9) | | |
| P66 | pinned headers (G12) | | |
| P58, P66 | media viewer | | |
| P60, P66 | sidebar (A7) | | |
| P66 | long press as a second action | | |
| P66 | text guard | | |
| P102 | time picker | | |
| #21, #37 | the pane as a sheet, a dialog and a popover | | |
| #20 | menu sheet | | |
| P66 | pointer overscroll (needs a mouse or touchpad, not part of this session) | | |

A line "Signed off P16:", "Signed off P23:" and "Signed off P66:", each followed by the date, ends
this file. Pascal writes them.

## What the agent review found before the session (P16, P23)

Rendered 2026-12-23 at 360 × 700: the swipe row armed on both sides, in light, dark, high contrast,
RTL and at 200 % text; the pull armed in light and dark; the context menu in light and high-contrast
dark. Corners, separators, mirroring and contrast hold. The menu opens start-aligned without an
arrow and its row stays highlighted.

- Open for part 2: the armed "read" icon, see there. The code sets full opacity; the icon file has
  `fill-opacity` 0.5.
- Fixed: a committed swipe could act on another item when the list jumped before the row had
  settled.
- Fixed: the demo's `--state=armed` still held 96 px, from before P69 moved the arm distance to
  144 px, and so showed a pull that was not armed. `dev/device.md` still asked for 71 and 72 px.

## Two rules of the specs to decide

Both came out of the code review of 2026-12-23. The code does what the spec says; the question is
whether the spec is right.

- **Catching a bounce** (part 1, `scroll-view.md`). Throw a list against its end and put the finger
  back while it springs. The position goes on from the P78 curve read backwards, and the curve is
  almost flat there: the finger then moves up to a few hundred px before the content follows. The
  alternative is to let the content follow the finger from where it was caught.
- **Pinching a picture that springs back from past 4×** (part 6, `media-viewer.md`, "Zoom"). The
  formula takes the zoom at the pinch's claim and puts it through the band once more: from 4.4 the
  picture jumps to 4.18 as the fingers touch it. M16 says a gesture goes on from the view it finds.
  The page and the pan do since this review; the pinch would need the same line in the spec.
