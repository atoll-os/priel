# `PrielMediaViewer`, specified

The spec for the full-screen viewer: one picture that fills the screen, pages sideways to its
neighbours, dismisses on a drag down and zooms by pinch and double tap. P58 builds the widget from
it and chooses nothing: no distance, no spring, no string. A gap here means stop and report.

Written 2026-12-09 by `paid-opus` with Fable (plan phase P57). This is not an invention: the
viewer of the demo's Photos app (P73, P82, `demo/apps/demo-photos.c`) does all of it already, and
this file is that working behaviour written down, with the values traded for the vocabulary's
wherever the demo picked its own. Where the two differ the file wins and the difference is listed
under "Findings" for P58 to fix in the app. Revised by Fable on 2026-12-10; each row that changed
says so and says what the draft had.

Values come from [adwaita-vocabulary.md](adwaita-vocabulary.md); the arbitration between paging,
dismiss, pan and pinch is [touch-arbitration.md](touch-arbitration.md) (P50), rows C22 to C25 and
point 1, and this file adds no rule to it. Numbers marked *measured* come from
`AdwSpringAnimation` asked for its values and from renders under `dev/headless-run` at 360 × 740
on 2026-12-09, with GTK 4.24.2 and libadwaita 1.10.0 installed. Source lines are GTK's source
4.23.2 (`gtk/`), libadwaita `42f647ff` (`src/`), the stylesheet inside the installed
`libadwaita-1.so.0` (1.10.0), and the installed headers under `/usr/include/gtk-4.0` and
`/usr/include/libadwaita-1`. Everything relied on exists at the API floor of P89, GTK 4.22 and
libadwaita 1.9: the newest call in this file is `gtk_graphics_offload_set_black_background`
(`gtkgraphicsoffload.h:71`, since 4.16), and it is the app's, not the viewer's.

## The widget in one paragraph

The viewer shows one item at a time, as large as it fits, on a backdrop that hides whatever the app
was showing. A finger that moves sideways carries the picture with it 1:1 and the neighbour follows
across a 12 px gap; past the commit distance the release lands on that neighbour. A finger that
moves down carries the picture down 1:1, the backdrop fades from the window's colour to the
dimming libadwaita puts over covered content, and the picture shrinks a little as it goes; past
144 px the release gives the picture back to the tile it came from and the viewer closes. Two
fingers zoom to 4× and one finger then pans, with the vocabulary's band at every limit and the
navigation spring back from it. A double tap toggles between fit and 2.5×, centred on the tap. The
chrome — a back button, the counter, two zoom buttons, a caption — is `.osd` and it is gone while
a finger moves the picture.
There is no blur, no lift, no shadow and no timer.

## What it is, and how an app presents it

**A widget.** `PrielMediaViewer` is a final `GtkWidget` the app puts over its own content, as the
Photos app does (`demo/apps/demo-photos.c:1754`: "The viewer lies over the whole page, the header
bar included"). It is not a window, not a dialog and not a presentation mode, and it carries what
those would have given it by itself: it takes the focus when it opens and keeps it inside itself,
it marks itself modal for assistive technology, it binds Escape, and it tells the app it is done
with `::closed`.

| Decision | Value | Reason |
|---|---|---|
| Kind | a final `GtkWidget`, CSS name `media-viewer`, that an app adds as the overlay child of a `GtkOverlay` | The only option that can grow the picture out of the tile it was tapped on: the tile and the viewer must be in one coordinate space for `hero` to exist, and `gtk_widget_compute_bounds` only crosses widgets in one window |
| Where it goes | in a `GtkOverlay` **above** the app's `AdwNavigationView`, not inside one of its pages | Inside a page, the navigation view's back swipe owns the leading 32 px strip (decision 0001 rule 2), and a page turn that starts under the thumb's resting place would go back instead. Above the view, no ancestor has a horizontal tracker and C22 is the whole rule |
| The app's header bar | gone, because the viewer covers it. The viewer draws its own back button | The picture is the content and a header bar over it is 46 px of the picture spent on a title nobody reads while looking at a photo (`adwaita-vocabulary.md`, the measured header bar) |
| Window title | none. The viewer sets no title and the app keeps its own | A widget cannot set a title, and the thing on screen has a caption of its own |
| Escape | the viewer's own binding on `viewer.close` | `AdwDialog` closes on Escape (`adw-dialog.c:633`) and a full-screen surface that did not would be the only one that does not |
| The system's back | the app maps it to `viewer.close`. On VibeOS the compositor's back reaches the app, not the widget | P50 point 8's last row: the app was cancelled, so the viewer must be closable without a gesture |
| Focus | on open the viewer grabs the focus and keeps it: focus moves only inside it until it closes, then it goes back where it was | What `AdwDialog` does, and it is a widget too, so the mechanism is available to one. Without it Tab walks into the gallery nobody can see |
| Modality | `GTK_ACCESSIBLE_PROPERTY_MODAL` TRUE while open (`gtkenums.h:1674`) | The screen reader must not offer the covered page. There is no other way to say it from a widget |

What the rejected options cannot reach:

- **An `AdwDialog` shown fullscreen.** There is no such presentation. `AdwDialogPresentationMode`
  has exactly `ADW_DIALOG_AUTO`, `ADW_DIALOG_FLOATING` and `ADW_DIALOG_BOTTOM_SHEET`
  (`adw-dialog.h:25-27`), *measured:* the enum has three values. Floating means
  `AdwFloatingSheet`: side margins, a 15 px radius and a maximum width, so the picture cannot
  reach the screen's edges, and the sheet's own entrance scales the whole surface from 0.8
  (`adw-floating-sheet.c:22`, `:221`) — an animation the hero would have to fight. Bottom sheet
  brings a second drag-down close on the viewer's own axis.
- **A presentation of its own.** A new `AdwDialogPresentationMode` is libadwaita's to add, and
  this file may not ask for one; a `GtkWindow` of its own puts the tile in another surface, which
  loses the hero, and on a phone compositor a second toplevel is a second entry in the task
  switcher for something that is one gesture deep.
- **A page pushed on the navigation view.** It would bring Escape, the back button and the back
  swipe for nothing, and that is why it is tempting; but the back swipe and paging are the same
  drag on the same edge, and a push transition cannot be a picture growing out of its tile.

## Paging: who owns the mechanism

The viewer owns it. It does not host an `AdwCarousel` and it does not host a `PrielViewPager`.

| Candidate | Why not |
|---|---|
| `AdwCarousel` | *Measured:* it holds widgets and not pages (`adw-carousel.h:30`, `:33`, `:36` take a `GtkWidget`), so every item of a gallery is a widget at once, and a carousel of ten thousand pictures is ten thousand widgets. Its spacing is 0 and its scroll spring is (1, 0.5, 500), not the navigation spring (*measured* from the installed library); it is final (`adw-carousel.h:24`), so neither can be changed from outside. It binds the plain arrow keys, `Page_Up`, `Page_Down`, `Home` and `End` (`adw-carousel.c:1167-1188`) — the keys a zoomed picture needs for panning. It has `allow-scroll-wheel` TRUE by default (`adw-carousel.h:87-90`), which P50 leaves to this spec. And it moves its own children, so the zoom and the pan would be a transform inside a page whose position the carousel owns: two things moving the same picture |
| `PrielViewPager` (P51) | It is the spec for switching between the top-level views of an app, with a switcher and an `AdwViewStack` of named pages; `view-pager.md` says so and forbids the use this would be. Its pages touch edge to edge (its decision 7), the viewer needs a gap; its drag never carries a zoom or a pan; and its commit distance is its own. The two share the arbitration rule and the spring, which live in `touch-arbitration.md` and the vocabulary, not in either widget |
| What they share | nothing to write twice. The decision at the release is one function for all of Priel, `ebb_settle_direction` over `ebb_decide` in `behaviour/`, and both widgets call it with their own extent. The offset, the gap, the band and the neighbour's place are the viewer's |

So the viewer keeps one horizontal offset, `page`, and draws at most three items: the one at
`position` and its two neighbours, each `W + 12` px apart. A neighbour is created when the offset
leaves 0 and destroyed when it settles back, so the gallery costs three widgets at any moment.

### When a pan hands back to paging

A zoomed picture pans, and the pan is the scrolling family (C24). The handoff is inside that one
gesture and needs no second claim: point 1 says the lock is on who owns the touch, not on what the
owner may do with it.

| Case | Rule |
|---|---|
| The pan has range left on the axis it is moving | the pan takes all of it. `page` stays 0 |
| The pan reaches the picture's horizontal limit | the pan stops at the limit and every further pixel of sideways travel becomes `page`, 1:1, in the same gesture. The picture at the limit stays where it is and the neighbour comes in behind it |
| That release | decides paging by the commit distance below, exactly as a drag that started at fit size. A commit lands on the neighbour at fit size; a cancel springs `page` back to 0 and the pan stays where the finger left it |
| The pan reaches its vertical limit | the surplus goes into the band, never into the dismiss. A dismiss is not asked while the picture is zoomed (C24) |
| There is no picture that way | the surplus goes through the band as at any end, below |
| The picture is back at fit size | paging claims again from the next touch (point 1, last sentence) |

## Geometry

| Decision | Value | Reason |
|---|---|---|
| The fit rect | the item's natural size (`gtk_widget_measure`) scaled by `min (W / nw, H / nh)`, centred. For an item with no natural size the viewer's whole area | A `GtkPicture` with `can-shrink` TRUE reports the texture's size as its natural one (*measured:* `content-fit` is `CONTAIN`, `can-shrink` TRUE), so the aspect is readable from any item without a new interface. A viewfinder has no aspect to respect |
| Zoom | the fit rect scaled by `zoom` about the viewer's centre, plus the pan. `zoom` 1 is fit | One number for "how much larger than fitting", which is what the pinch, the double tap and the keys all set |
| What the item is allocated | that rect, in whole pixels. The item is not transformed at rest | `AdwBottomSheet` rounds every position (`adw-bottom-sheet.c:630`). A `GtkPicture` allocated the rect renders its texture at that size, which is sharper than a scaled snapshot, and an untransformed, unclipped, opaque item is the only one `GtkGraphicsOffload` accepts |
| Pan limits | `mx = max (0, (fit.width × zoom − W) / 2)`, `my` likewise with the height, as `pan_limits` (`demo-photos.c:461-470`) | The picture may be moved exactly as far as it hangs over the edge, so a corner can be reached and no further |
| Gap between items | 12 px of backdrop. No new value: it is Adwaita's content spacing, the step the rich list and the boxed list already use | Two photographs side by side with no gap read as one picture, and the gap is what says the drag is moving between two things. 12 px is also what the Photos viewer uses (`PAGE_GAP`, `demo-photos.c:18`) |
| Neighbour's place | `page ± (W + 12)`, each at its own fit size | Each item fits on its own, so a portrait beside a landscape is not cropped to match |
| Clip | none at rest. During the hero the viewer clips to the interpolated rect in its own `snapshot` | A clip node around the item costs graphics offload (`gtk/gtkgraphicsoffload.c:55`), and the only moment the viewer needs one is while the picture is on its way out of a tile |
| Travel during a dismiss | the picture follows the finger on both axes, `dx` and `dy`, 1:1, with no resistance. Only `dy` decides | The hand is carrying the picture; a picture that refuses to go sideways while the finger does feels stuck. P50 enables only the downward direction, so `dy` never goes below 0 |
| Shrink during a dismiss | the picture scales from 1 to 0.8 as the backdrop fades, `scale = 0.8 + 0.2 × reveal` | `AdwFloatingSheet`'s `MIN_SCALE` is 0.8 (`adw-floating-sheet.c:22`) and it is applied as `MIN_SCALE + (1 − MIN_SCALE) × progress` (`:221`): the scale Adwaita already uses for a surface arriving or leaving. The picture that is going away is getting smaller, which is the one thing a dialog and a photo have in common here |
| Backdrop | two nodes filling the viewer: `.dimming` at `--shade-color` and `.backdrop` at `--window-bg-color` over it. The backdrop's opacity is `reveal`, the dimming's is 1 while the viewer is open | The fade is between two existing variables and no literal. At rest the window colour is opaque and nothing behind shows; at the commit distance what is left is `--shade-color`, the dimming libadwaita puts over content something else covers (`navigation-view > dimming`, `overlay-split-view > dimming`, the installed stylesheet). So a picture being dragged away reveals the gallery under the same dimming a bottom sheet leaves over it |
| The reveal fraction | `reveal = 1 − min (1, dy / dismiss_fade_px)`, and `dismiss_fade_px` is 288, twice the commit distance: 0.5 at the commit distance, 0 at 288 px. A new preset value | The backdrop must still be there at the commit distance, because a release there may still be a cancel, and the fade must end inside the travel a thumb makes. With no `armed` haptic and no second state, the fade and the shrink are the only sign of how far the dismiss has got, so they have to use the range the hand uses: a thumb that starts in the middle of a 740 px screen runs out of reach before 300 px. Half way at the commit distance is also the one fraction that can be read without a mark: more backdrop than gallery, and a release at rest returns; more gallery than backdrop, and it closes. Past 288 px the picture travels on over the dimmed gallery at 0.8. *The draft faded over 432 px, three times the commit distance, which put the last third of the fade and of the shrink where the row below says a thumb does not reach; revised by Fable, 2026-12-10. The Photos viewer fades over 0.6 × H, 444 px at 740* |
| Commit distance, dismiss | 144 px of downward travel, at every window size and text scale: the preset's `dismiss_arm_px`, a new field of its own | The picture moves 1:1, so 144 px of finger is 144 px of picture: a fifth of a 740 px screen, a movement of the thumb and not of the hand. The swipe row's max(72 px, 35 %) is the horizontal tracker's and does not carry over: 35 % of 740 px is 259 px, which a thumb reaches only by regripping, and 35 % of the same phone held sideways is 126 px, so one movement would close the viewer in one orientation and not in the other. Thumb reach only gives a ceiling, though. What puts the number at 144 is that the flick rule below already serves every quick dismiss, so the distance is only ever met by a slow drag, and for that it must be far enough that a picture pulled down a little and held by a hand that then changes its mind stays a cancel. 144 is twice the preset's `arm_px`, the doubling the refresh view makes. **It is not read from `band_arm_px`,** although the number is the same: that field is finger travel *under the band*, chosen so that 62 to 72 px of gap uncover a 48 px indicator (`end-of-content.md`, "Arm distance"), and the dismiss has no band and no indicator. Two distances with two reasons in one field would mean the device review cannot tune one without moving the other. *The draft shared the field; revised by Fable, 2026-12-10. The Photos viewer uses max(72 px, 20 % of the height), 148 px at 740 — 4 px away, from a fraction* |
| Flick, dismiss | the preset's `flick_velocity`: 300 px/s downwards for a touch, 600 scroll units/s for a touchpad. At or above it any travel above 0 commits | The preset, unchanged, as the pager and the row use it |
| Commit distance, paging | `ebb_is_armed (page, W, preset)`: max(72 px, 35 % of the width), 126 px at 360, and the same flick | `view-pager.md`, "The commit distance", word for word. One horizontal drag means one distance everywhere in Priel, and the viewer is not the place to teach a second |
| The band at the first and last item | `page` through `ebb_rubber_band (0.55 × x, 1 / W)` for `x` px of travel past the end, the refresh view's curve: 56 px of offset for 120 px of travel at 360 | `end-of-content.md`, "One curve at every end". The pager does not overshoot because it has a switcher that says where you are; the viewer has nothing but the picture, so the end has to be felt |

## The gesture

| Step | Rule |
|---|---|
| Who may claim | the paging tracker (horizontal), the dismiss tracker (vertical, downward only), the pan (the scrolling family, only while `zoom > 1`), the pinch, and a click gesture for the taps |
| The claim | P50 point 1, unchanged: at the tracker threshold, 16 px, the travel along the axis must be at least the travel across it; on an exact tie the vertical one wins; the claim is never revised. A zoomed picture claims at the drag threshold in every direction and neither tracker is asked (C24) |
| The pinch | claims when the second finger lands, if nothing has claimed yet (C25), and takes the touch from everyone |
| While a tracker owns the touch | the picture follows along whatever axes the owner can move: paging moves `page` only, the dismiss moves `dx` and `dy`, the pan moves the pan and then `page` |
| The origin | the view's values at the claim, as `self->start` (`demo-photos.c:823`), so a drag that catches a settle continues from where the settle was |
| Velocity | the preset's estimator over the release, in px/s, divided by the extent of the axis for the spring's initial velocity |
| A tap | `GtkGestureClick`. A single press and release toggles the chrome one `gtk-double-click-time` later, 400 ms as installed (*measured*, `gtk-double-click-time` 400, `gtk-double-click-distance` 5, `gtksettings.c:331`, `:341`), if no second press came. A second press within that window is the double tap and no chrome toggle happens |
| A long press | nothing. The viewer has no context menu; the app's share and delete live in its chrome |
| Cancel | a touch cancel settles everything back to rest with velocity 0: no close, no page turn, no haptic, no announcement |

## States

Every row has a reference built from stock widgets in `tests/reftests/media-viewer/`. P58 renders
the widget into each state through its seam at 360 × 740 and compares, in light, dark, `hc`,
`hc-dark` and RTL. The item is a 3:2 landscape picture, so the fit rect is 360 × 240 at (0, 250).
Where the gallery behind the viewer matters it is three columns of 108 px tiles with 12 px side
margins and 6 px gaps, the first row at y 100.

| State | Driven values | Shows |
|---|---|---|
| `rest` | `reveal` 1, `hero` 1, `zoom` 1, chrome on | the picture 360 × 240 at (0, 250) on an opaque `--window-bg-color` backdrop. The chrome's row 12 px below the top edge, 34 px high: the back button 34 × 34 at (12, 12), the counter pill 74 × 26 centred (*measured*), the two zoom buttons at x 274 and 314, ending 12 px from the end edge (*measured:* `button.osd.circular` is 34 × 34) |
| `chrome-hidden` | as `rest`, chrome off | the same picture and backdrop, nothing over it |
| `captioned` | as `rest`, a caption | as `rest` with a second `.osd` pill centred 12 px above the bottom edge, 163 × 25 for "Dune path, 14 July 2026" (*measured*) |
| `paging` | `page` −120 | the picture at x −120, the next item's leading edge at x 252, 12 px of backdrop between them at x 240 to 251. Chrome off |
| `paging-at-end` | `page` +56, first item | 120 px of travel towards an item that does not exist, through the band: the picture at x 56 and 56 px of backdrop at the start edge. Chrome off |
| `dragging-away` | `dy` 144, `reveal` 0.5 | the picture 324 × 216 at (18, 406), scaled 0.9 about its own centre, which has moved down by 144. The backdrop at 0.5 over the dimming, so the gallery shows through both. Chrome off |
| `zoomed` | `zoom` 2.5 | the picture 900 × 600 at (−270, 70), the viewer full of it. Chrome off |
| `zoomed-panned` | `zoom` 2.5, `pan-x` +270 | the same picture at (0, 70): panned to its start-side limit, its leading edge flush with the viewer's. Chrome off |
| `zoom-band-min` | `zoom` 0.8, the band's lower cap | the picture 288 × 192 at (36, 274), the backdrop all around it. Chrome off |
| `zoom-band-max` | `zoom` 5, the band's upper cap | the picture 1800 × 1200 at (−720, −230), clipped by the screen. Chrome off |
| `hero` | `hero` 0.5, `reveal` 0.5 | half-way out of the first tile: the clip 234 × 424 at (6, 50), the picture 261 × 174 at (−8, 175) inside it, the backdrop at 0.5 over the dimming. Chrome off |

Notes on the references:

- A reference cannot transform a widget, so each piece is a `GtkBox` placed by its margins and
  sized by `min-width` and `min-height`, as the view-pager references do. The pieces are the
  overlay children of a `GtkOverlay`, which do not contribute to its measurement
  (`gtk_overlay_layout_child_set_measure` is FALSE by default), so a 1800 px picture does not
  inflate anything.
- The picture stands in as a box with a diagonal gradient, so two zoom levels are different
  pixels. The real item is the app's widget and the reference says nothing about it.
- `.clip` exists in the `hero` reference only, as a `GtkOverlay` with `overflow: hidden`. The
  widget has no such node: it clips in its own `snapshot`.
- The chrome is present in every reference and carries the state's opacity, which is 0 where the
  chrome is off.
- The reference CSS holds the stylesheet below under those class names, plus the margins,
  sizes and opacities of its state.

## CSS nodes and stylesheet

```
media-viewer[.chrome-visible]
├── widget.dimming
├── widget.backdrop
├── <item at position − 1>                      while paging only
├── <item at position>
├── <item at position + 1>                      while paging only
└── widget.chrome
    ├── button.osd.circular                     the back button
    ├── label.osd.counter
    ├── label.osd.caption                       with a caption only
    └── <chrome>                                the app's widget, if any
```

The dimming, the backdrop and the chrome are private widgets. The items are the app's, created by
the create function and parented directly: nothing of the viewer's lies between the viewer and the
item, so an item that can be offloaded still can be.

```css
media-viewer > .dimming { background: var(--shade-color); }
media-viewer > .backdrop { background: var(--window-bg-color); }

media-viewer > .chrome {
  opacity: 0;
  transition: opacity 200ms cubic-bezier(0.25, 0.46, 0.45, 0.94);
}

media-viewer.chrome-visible > .chrome { opacity: 1; }

media-viewer > .chrome > .counter,
media-viewer > .chrome > .caption {
  padding: 4px 12px;
  border-radius: 9999px;
}

@media (prefers-contrast: more) {
  media-viewer > .chrome > .counter,
  media-viewer > .chrome > .caption { box-shadow: 0 0 0 1px currentColor; }
}
```

`.osd` brings both colours, `RGB(255 255 255 / 90%)` on `RGB(0 0 0 / 70%)`, and no radius
(`_common.scss:43`, `_colors.scss:291`), so the two pills bring the pill radius themselves,
9999px as `.pill` has it in the installed stylesheet, with the Photos app's padding
(`.photo-counter`, `demo/demo.css`). `.osd` on something that is not a button has no
high-contrast rule, and the 1 px `currentColor` ring is the only treatment an OSD surface has
(`_buttons.scss:121`), so the rule above gives the pills what `button.osd` gets for free. The
backdrop's opacity is set by the widget on the node, not in CSS: it is a driven value.

## Zoom

| Decision | Value | Reason |
|---|---|---|
| Maximum | 4 × the fit size, the preset's `zoom_max` | The survey of the hand-written apps found 4× in VibeOS Software's viewer (`software/src/sw-viewer.h`, the brief of P57), and the demo's Photos viewer took the same (`ZOOM_MAX`, `demo-photos.c:19`). At 4× a picture fitted to 360 px is 1440 px wide, which is more than a phone screen can show of any sensor's output: past it the person is looking at interpolation |
| Minimum | fit, `zoom` 1 | Below fit there is backdrop where the picture could be, and the gallery is how several pictures are seen. The brief's minimum, unchanged |
| What the pinch asks for | `z = zoom at the pinch's claim × the gesture's scale`, about the bounding box's centre (`gtk_gesture_get_bounding_box_center`, `gtk/gtkgesture.c:1418`), with the point between the fingers kept under them | `GtkGestureZoom` reports only `scale-delta` (`gtkgesturezoom.h:46`), so the centre has to be asked for separately. Keeping the point under the fingers is the whole of what a pinch means |
| Past either limit | the vocabulary's band on the **ratio**, not on a distance, with the preset's `rubber_band_c` in front as at every other end and the preset's `zoom_band`, a quarter, as its extent: above, `4 × (1 + ebb_rubber_band (0.55 × (z / 4 − 1), 1 / zoom_band))`, which reaches 5 and no further; below, `1 / (1 + ebb_rubber_band (0.55 × (1 / z − 1), 1 / zoom_band))`, which reaches 0.8. *Computed:* fingers asking for 5 show 4.35 and asking for 8 show 4.69; asking for 0.8 show 0.92 and asking for 0.5 show 0.85 | `end-of-content.md`, "One curve at every end", is `ebb_rubber_band (0.55 × x, 1 / D)`, and this is that curve with `x` the ratio past the limit and `D` a quarter. The 0.55 matters: without it the band's slope at the limit is 1, the picture goes on following the fingers exactly, and the limit is somewhere the hand has passed without feeling it. With it the picture falls behind the fingers from the first moment, as the gap of a refresh view and the last picture of the gallery do. *The draft left the 0.55 out and wrote the extent as a literal; revised by Fable, 2026-12-10.* The extent is the one number here with nothing measured behind it, and a quarter is kept for what it produces: the lower cap, 0.8, is `AdwFloatingSheet`'s `MIN_SCALE` (`adw-floating-sheet.c:22`) and the scale the dismiss ends at, so the smallest a finger can make the picture is the same whichever gesture is doing it, and the upper cap is its reciprocal, which a band in ratios gives for free. A band in zoom units instead of ratios would be a quarter of a step at the bottom and a sixteenth at the top for the same finger travel. It is a preset field so that the device review of P66 can change the feel in one place |
| Return from the band | the navigation spring (1, 1, 1000), clamp TRUE, velocity 0, at the pinch's end. *Measured:* 260 ms from 4.4 back to 4 | The spring of every settle in Priel. Velocity 0 because a pinch has no release velocity worth projecting: the fingers are converging |
| The snap to fit | at the pinch's end a zoom within 0.001 of 1 is 1, and the pan is centred | Without it a picture at 1.0004 keeps a pan of a fraction of a pixel and is no longer offloadable, for a difference nobody can see. *The Photos viewer snaps below 1.05, which also snaps a deliberate 1.02 away* |
| Double tap | toggles: from fit to `zoom_double_tap`, 2.5; from anything above fit back to fit. Centred on the tap, the tapped point kept under the finger | A double tap exists to read what is in the picture, so it should land near the maximum and not in the middle of the range — the geometric middle is 2 — while leaving the pinch something visible above it. 2.5 is the Photos viewer's (`ZOOM_DOUBLE`, `demo-photos.c:20`) |
| The keys and the buttons | × 1.5 and ÷ 1.5 per press, the preset's `zoom_key_step`, clamped into [1, 4]: four presses from fit reach the maximum. `viewer.zoom-reset` goes to fit | A step small enough to aim with and large enough that the range is crossed in a few presses. No band: a band is something a finger comes back from, and a key has let go already |
| Ctrl and the wheel | one discrete step is one `zoom_key_step`, about the pointer | See "Pointer, touchpad and keyboard" |
| Paged away | the zoom goes back to fit and the pan to the centre, at the landing (M8). Coming back to the item shows it at fit | The zoom belongs to the gesture and not to the item: a gallery that remembers a zoom per picture is state nobody asked for, and a picture that comes back at 4× hides where in it the person is. The Photos viewer does the same (`commit_after`, `demo-photos.c:681-683`) |
| Closed and opened again | fit | As above, and the open is the hero: it ends at the fit rect by construction |

## The chrome

One row along the top and, when the app sets them, a caption and its own bar along the bottom.
Everything in it is `.osd`.

| Piece | Where | What |
|---|---|---|
| Back button | the start edge, 12 px in, 12 px below the top | `button.osd.circular`, `go-previous-symbolic`, 34 × 34 (*measured*), tooltip and accessible label *Close*. It activates `viewer.close` |
| Counter | centred on that row | `label.osd.counter`, the pill, "%u of %u". *Measured:* 74 × 26 at 100 %, 124 × 44 at 200 % |
| Zoom out, zoom in | the end edge, 12 px in, in that order with 6 px between them | two `button.osd.circular`, `zoom-out-symbolic` and `zoom-in-symbolic`, 34 × 34 each, activating `viewer.zoom-out` and `viewer.zoom-in`. Insensitive at the end of the range they point to |
| Caption | centred, 12 px above the bottom edge, above the app's bar if there is one | `label.osd.caption`, the same pill, the `caption` property. Wrapping, at most two lines, ellipsised after that |
| The app's bar | across the bottom, 12 px from each side and from the bottom, its natural height | the `chrome` property: a widget for what only the app has, a seek bar, a share button, a delete button |

| Decision | Value | Reason |
|---|---|---|
| Why the zoom buttons are always there, on a phone too | because a pinch is the only other way in, and not every hand makes one | Defect D3 of P50 is owed by this file: a pointer has no pinch. libadwaita has no viewer of its own to copy — there is no viewer widget in `/usr/include/libadwaita-1` — so the decision is made from the HIG's reason, that a gesture may never be the only path to an action. The same reason covers a hand that cannot pinch, which is why the buttons do not disappear on a touchscreen |
| Visible when | the viewer opens. A single tap toggles it | The first thing wanted after opening is to get back out, and that is the back button. The tap is the universal way to get a picture to itself |
| Hidden while | a gesture owns the touch, through the settle that finishes it, and during the hero in either direction. It hides at the claim | The chrome is over the picture the finger is carrying, and `.osd` over a moving picture is the one thing in the viewer that does not move with it |
| The zoom actions | `viewer.zoom-in`, `viewer.zoom-out` and `viewer.zoom-reset`, by button, by key or by Ctrl and the wheel, neither hide the chrome nor bring it back: it stays as it was through M15 and after it, whatever the zoom | The buttons are in the chrome. If the settle of M15 hid it, or a zoom above fit kept it hidden, the first press of the zoom-in button would take away the button under the finger, and the four presses from fit to 4× would have four taps between them — for the hand the buttons exist for. A keyboard's focus stands on those buttons too and would lose its place. *The draft hid the chrome while anything moved and whenever the zoom was above fit; revised by Fable, 2026-12-10* |
| Back when | the viewer returns to rest after a gesture, if it was visible before the gesture and the zoom is fit | It remembers, because a page turn is not a request to change what is on screen. *The Photos viewer forgets, and the chrome has to be tapped back after every swipe* |
| Zoomed by a pinch or a double tap | hidden, and it stays hidden until a tap | At 4× the picture is the whole point and the chrome covers a corner of what is being read. A tap brings it back without leaving the zoom, and from then on the buttons step the zoom with the chrome in place |
| Timer | none | A timer that hides what is being read needs a duration, and the only ones Adwaita has are a toast's five seconds and the 200 ms state change — neither is about reading. The brief allows no timer, and this is the reason |
| Transition | `opacity` 0 ↔ 1 over 200 ms on `cubic-bezier(0.25, 0.46, 0.45, 0.94)`, in CSS | Adwaita's 200 ms state change, the stylesheet's `$ease-out-quad`, the curve of 155 rules. *The Photos viewer animates the property from C over 200 ms with the default easing (`chrome_show`, `demo-photos.c:1425-1434`), so its curve is `ADW_EASE` and not the stylesheet's* |
| Hit testing | `can-target` FALSE while the chrome is not visible | At opacity 0 a button is still a target, and a tap meant for the picture would press an invisible back button. The Photos viewer does the same (`chrome_show`) |
| The item's own targets | none: the item is `can-target` FALSE | Every touch inside the viewer belongs to the arbitration P50 fixes, and a button inside the item would claim before any of the trackers were asked. An app's controls go in the chrome, where the viewer is not listening |

## Motion

The viewer has one moving state, the **view**: `page`, `dx`, `dy`, `reveal`, `hero`, `zoom`,
`pan-x`, `pan-y`. Every settle is a single `AdwSpringAnimation` over a **progress** from 0 to 1
with the navigation spring (damping 1, mass 1, stiffness 1000), epsilon at its default,
**clamp TRUE**, and the viewer lerps the whole view from where the finger left it to the target
view. The Photos viewer does exactly this (`anim_tick`, `demo-photos.c:596-624`), and it is why
there is one duration in the table instead of one per property: a dismiss that also carried the
picture sideways arrives on both axes at once.

Clamp TRUE everywhere. Past a committed page there is no further picture to bring in, past rest
the wrong neighbour would show for a few frames, and past a zoom limit the band exists to stop
exactly that.

*Measured*, `adw_spring_animation_get_estimated_duration` over progress 0 to 1, clamped: 292 ms at
velocity 0, 291 ms at 1.0 /s, 290 ms at 2.5 /s, 287 ms at 5.0 /s, 293 ms at −1.0 /s. So no settle
in the viewer takes longer than 293 ms, whatever the release velocity. Unclamped the same spring
reports 218 ms, and a settle animated in pixels reports 420 to 510 ms, because the epsilon is then
a thousandth of a pixel (`adwaita-vocabulary.md`, the note under the navigation spring). The
initial velocity is the release velocity along the axis that decided, divided by the distance that
settle covers on it.

"Reduced" is `gtk-interface-reduced-motion`, read from `GtkSettings`. "Off" is
`gtk-enable-animations` FALSE; `adw_animation_play` then emits `done` before it returns
(`adw-animation.c:229-231`), so whatever a row's end does happens inside the call.

| # | Trigger | What moves | From, to | Driver | Clamp | Reduced | Off | A second touch |
|---|---|---|---|---|---|---|---|---|
| M1 | `priel_media_viewer_open_at (self, position)` | `hero`, `reveal` | 0, 0 → 1, 1 | spring, velocity 0 | TRUE | `hero` holds at 1 and `reveal` alone runs 0 → 1: the picture does not travel out of the tile, it appears at its fit rect as the backdrop closes | jumps | M16 |
| M2 | the paging tracker owns the touch and the finger moves | `page` | its value at the claim → the travel, 1:1, through the band at the first and last item | the finger | — | same | same | nothing. The claim is never revised, so a second finger during a page turn does not pinch |
| M3 | the dismiss tracker owns the touch and the finger moves | `dx`, `dy`, `reveal`, and the scale `0.8 + 0.2 × reveal` | their values at the claim → the travel, 1:1, `dy` never below 0 | the finger | — | same | same | nothing, as M2 |
| M4 | the pan owns the touch and the finger moves | `pan-x`, `pan-y`, and `page` once the horizontal limit is reached | their values at the claim → the travel inside the limits, the surplus through the band | the finger | — | same | same | nothing, as M2 |
| M5 | the pinch owns the touch | `zoom`, `pan-x`, `pan-y`. `page`, `dx` and `dy` are set to 0 and `reveal` and `hero` to 1 within the frame the pinch claims in | their values at the claim → the ratio about the bounding box's centre, through the band past either limit | the two fingers | — | same | same | a third finger changes nothing: `GtkGestureZoom` keeps the first two |
| M6 | release, and paging commits | the progress, so the whole view runs to the neighbour at fit | current → the neighbour's rest view | spring, release velocity ÷ (W + 12) | TRUE | same | jumps | M16 |
| M7 | release, and paging cancels | the progress, back | current → the rest view of the item it began with | spring, release velocity ÷ (W + 12) | TRUE | same | jumps | M16 |
| M8 | M6 has ended | the landing: `position` changes, `page` is 0, `zoom` is 1 and the pan is centred, the counter is set, the item left behind is destroyed, the new neighbour is created, the chrome comes back if it was visible before the gesture, and the viewer announces | | none | — | same | same | — |
| M9 | release, and the dismiss commits | `hero` and `reveal` to 0, `dx` and `dy` on to the tile's rect. With no tile for the item the picture stays where the finger left it and its opacity runs to 0 instead | current → the tile's rect, or a crossfade | spring, release velocity ÷ the distance left to the tile | TRUE | `hero` jumps to 0 and `reveal` alone runs to 0: the picture fades where it stands and does not fly into a tile | jumps | M16, and the close is given up: the view returns under the finger |
| M10 | M9 has ended | the viewer emits `::closed`, destroys its items and is at rest, closed. The app removes it or hides it | | none | — | same | same | — |
| M11 | release, and the dismiss cancels | the progress, back | current → the rest view | spring, release velocity ÷ `dismiss_fade_px` | TRUE | same | jumps | M16 |
| M12 | the pinch ends inside the limits | the progress, to the nearest resting view: a `zoom` within 0.001 of 1 becomes 1 with the pan centred, and a pan outside its limits comes back inside them | current → the rest view | spring, velocity 0 | TRUE | same | jumps | M16 |
| M13 | the pinch ends in the band | the progress, so `zoom` returns to 4 or to 1 and the pan follows. *Measured:* 260 ms from 4.4 to 4 in pixels, 292 ms as a progress | current → the rest view | spring, velocity 0 | TRUE | same | jumps | M16 |
| M14 | a double tap | the progress: `zoom` to `zoom_double_tap` or back to 1, about the tapped point, the pan clamped at the end | current → the target view | spring, velocity 0 | TRUE | same | jumps | M16 |
| M15 | `viewer.zoom-in`, `viewer.zoom-out` or `viewer.zoom-reset`, by key, by button or by Ctrl and the wheel | the progress: `zoom` × or ÷ 1.5, clamped into [1, 4], about the viewer's centre for a key and about the pointer for the wheel. The chrome stays as it is | current → the target view | spring, velocity 0 | TRUE | same | jumps | M16 |
| M16 | a gesture claims while any settle runs | the spring stops where it is and is dropped. The gesture goes on from the view it finds, and that view is its origin | | the finger | — | same | cannot happen: a settle takes no time | — |
| M17 | the cancel: a touch cancel, or the viewer's direction of text changes during a claimed gesture | the progress to the rest view of the item the gesture began with, velocity 0. No page turn, no close, no haptic, no announcement | current → that rest view | spring, velocity 0 | TRUE | same | jumps | M16 |
| M18 | the drop: the model changes the item that is showing, or the item is removed, during a gesture or a settle | everything stops within the frame: the spring is dropped, the view is the rest view of whatever is at `position` now, the rest of the touch is ignored. No announcement | | none | — | same | same | — |
| M19 | the viewer is unmapped | every settle skips to its end, so M8 and M10 follow at once (`adw-animation.c:243-245`). A finger still down has decided nothing, so a claimed gesture ends at rest on the item it began with | | none | — | same | same | — |
| M20 | the chrome appears or hides | `opacity` of `.chrome`, in CSS, 200 ms, `cubic-bezier(0.25, 0.46, 0.45, 0.94)`. `can-target` follows at once, not at the end | 0 ↔ 1 | the CSS transition | — | GTK drops the transition itself | GTK drops the transition itself | the chrome hides at the claim either way |

### Reasons, by row

- **M1.** The hero is the one motion in the viewer no finger shaped, which is why it is also the
  one reduced motion changes. `reveal` runs with it so the backdrop closes as the picture grows,
  and the gallery is never visible behind a picture that is already full size.
- **M2 to M4.** 1:1, no resistance, through the band only past an end. The brief asks for it and
  every other Priel gesture does the same.
- **M5.** The pinch takes the view over: a pinch that begins while a dismiss settles must not
  leave the picture half way down the screen with a backdrop at 0.6, because the person has
  stopped dismissing and started looking. Setting the five values rather than animating them is
  right because the fingers are already on the picture and anything else would be a motion the
  hand did not ask for. The Photos viewer does the same (`zoom_begin_cb`, `demo-photos.c:934-955`).
- **M6, M7, M11.** One spring for the commit and the cancel, the one `AdwNavigationView` uses for
  a page that slides under a finger. `AdwCarousel`'s (1, 0.5, 500) is not used: that spring
  belongs to a widget whose pages are content standing in a row, and a viewer stands where a
  navigation transition would.
- **M8.** The commit is finished when the movement is, as `view-pager.md` M7 has it, so M16 can
  catch any settle: nothing has been committed until the picture has arrived. The zoom resetting
  here and not at the release means a caught settle still has the zoom the finger left.
- **M9, M10.** The picture goes back into the tile it came from, which is the only thing on screen
  that says where it went. `::closed` at the end and not at the release, for the same reason as
  M8: a second touch during the flight is a change of mind, and the app must not have torn the
  viewer down by then.
- **M11.** The return is a cancel and not a commit, so there is no haptic and nothing is
  announced: the picture is where it was.
- **M12.** The snap to fit is at the pinch's end and not continuously, so a pinch can pass
  through 1 without sticking. 0.001 is the spring's own epsilon: below it the difference is less
  than a thousandth of the fit size, which is a fraction of a pixel on any screen.
- **M13.** Velocity 0, because the fingers of a pinch are converging and their speed says nothing
  about where the zoom should land.
- **M14, M15.** A tap and a key both set a target the person named exactly, so neither carries a
  velocity. The spring is still the spring: a zoom that jumped would lose the connection between
  the point tapped and the point it ends up under.
- **M16.** `AdwCarousel` pauses its animation when a swipe begins (`adw-carousel.c:412-416`), and
  `PrielSwipeBin` and `PrielViewPager` catch a settle at the claim. The catch is at the claim and
  not at touch-down, so a tap on a settling picture toggles the chrome and leaves the settle
  running. The brief's realistic case is here: a pinch during a settling dismiss claims at the
  second finger, drops the spring and takes the view, M5.
- **M17.** The row `touch-arbitration.md` § 7 asks this file to name. A direction change during a
  gesture is a cancel because `page` means the opposite thing afterwards.
- **M18.** A spring towards a picture the model no longer has would show the person something the
  app has already thrown away.
- **M19.** `AdwAnimation` skips to its end on unmap by itself, so M8 and M10 need no code for this
  row. A page turn that was in flight therefore completes, which is what the person released for.
- **M20.** The only timed transition in the viewer, and it is in CSS because it is an opacity on a
  node, which is what CSS transitions are for. `can-target` at once rather than at the end, so a
  tap that hides the chrome cannot press the button it is hiding.

**What reduced motion changes, and what it does not.** Only M1 and M9: the picture no longer
travels between the tile and the screen, it appears and disappears at its fit rect while the
backdrop opens and closes. Nothing else changes, because every other motion in the table is a
finger moving the picture or a spring finishing what a finger began — and replacing a dismiss the
hand drove with a fade would take away the one thing the gesture is for, which is that the picture
goes where it was thrown. libadwaita draws the same line: it crossfades a navigation transition
only when no gesture drives it. The Photos viewer does the same (`canvas_fades`), and its tests
assert it (`tests/demo-photos-viewer.c`).

## Haptics

Two of the five events, consistent with `touch-arbitration.md` point 8: only the gesture that owns
the touch may fire, and `limit` is allowed once per touch and per limit.

| Event | Where | Why |
|---|---|---|
| The `commit` event | once, at the release that dismisses (M9), before the flight begins | The viewer is about to go away, so the confirmation has to come while the hand is still there. The Photos viewer fires exactly this and nothing else (`demo-photos.c`, the `AXIS_DISMISS` branch) |
| The `limit` event | the first time in a pinch that the zoom arrives at 4 from below, and the first time it arrives at 1 from above, so at most twice in one pinch. Only the pinch, which is the owner. A pinch that begins on a limit has not reached it: pinching in from fit goes into the band with no tick, until the zoom has been above fit in that same pinch | The obvious candidate the brief names. Once per limit per gesture is point 8's rule and it is what stops the buzzing: fingers at a limit jitter across it many times a second, and a hand that squeezes and spreads once gets one tap at each end. The limit a pinch begins on is left out because two fingers landing on a picture at fit never ask for exactly 1: the first frames of half of all pinches outwards would dip under it and tick, and the vocabulary has no distance that tells that tremor from intent. The band resists from the first moment and says "no further" there by itself. *The draft fired whenever the zoom reached 1; revised by Fable, 2026-12-10* |
| The `armed` event | nothing | A swipe row arms because its strip changes to a second state the finger can cross back and forth over without looking. The dismiss has no second state: `reveal` is continuous and the backdrop says where the gesture has got at every moment. A buzz at 144 px would also fire on every long downward drag that the dismiss claimed and the person then abandoned |
| The `selection` event | nothing | A page turn is not a choice from a set. `view-pager.md` decision 7 gives paging no haptic, and one drag may not mean two things in one toolkit |
| The `long_press` event | nothing | There is no long press |
| The band at the first and last item | nothing | An end reached by a finger is felt in the picture that stops following it, which is what `end-of-content.md` says the band is for. A buzz at every end of every gallery is the pattern point 8 exists to prevent |
| The pan reaching the picture's edge | nothing | It is not an end: the surplus becomes a page turn, and the picture carries on moving |

The names come from the preset's map (`src/priel-adwaita-preset.c`): `commit` → `window-close`,
`limit` → `bell-terminal`.

## What it shows

| Decision | Value | Reason |
|---|---|---|
| What an item is | **any widget.** The app gives the viewer a `GListModel` and a function that makes a widget for one of its items, as `gtk_list_box_bind_model` takes one (`gtklistbox.h:231`) | A `GdkPaintable` would cover a picture and nothing else: a `GtkVideo` has controls of its own, a camera viewfinder is a widget with a state, and both are named consumers. A widget also means the app may wrap the item in a `GtkGraphicsOffload` itself, which nothing the viewer could do for it |
| Why a model and not children | three widgets exist at any moment: the item at `position` and, while a drag is under way, its two neighbours. A model of ten thousand pictures costs three | The reason `AdwCarousel` is not hosted. A gallery is a model everywhere else in the app already, usually the same one the grid behind the viewer uses |
| When an item is made | the one at `position` when the viewer opens or the position changes; a neighbour at the claim of a horizontal drag, as `PrielViewPager` maps its neighbour at the claim and not at touch-down | A tap and a vertical drag then never build a widget that is not seen. The item is destroyed at the settle that leaves it |
| What the viewer does to an item | allocates it its rect, in whole pixels, every frame. It sets no property and no size request on it, and it reads only its natural size | Paging and zooming are then an allocation and not a transform, so an offloaded item stays offloaded while the finger moves it: a translation and a scale of the *allocation* is not a render-node transform at all |
| Where that breaks | the dismiss (a scale about the picture's centre) and the hero (a clip to the interpolated rect) are a transform node and a clip node, and `GtkGraphicsOffload` gives both up: clipping (`gtk/gtkgraphicsoffload.c:55`), transforms more complex than translations and scales (`:61`). GTK falls back to normal rendering by itself (`:41`), so there is nothing to handle | Those are the two motions that end the viewer, at most 293 ms each, after which the item is either gone or back at its rect and offloadable again. A viewer that never clipped and never scaled would have no hero and no dismiss |
| What the app must do for a video | wrap its `GtkVideo` in a `GtkGraphicsOffload` with `enabled` TRUE and `black-background` TRUE (`gtkgraphicsoffload.h:71`, since 4.16, guarded or required by the app, not by the viewer). Offload needs Linux and Wayland, an opaque dmabuf texture and no filter (`gtk/gtkgraphicsoffload.c:53-63`) | The item is the app's widget, so the offload is the app's too. The viewer promises only not to be the thing that stops it: no opacity on the item, no rounded corner, no filter, and the backdrop is a sibling node and not a parent with an alpha |
| The item takes no input | `can-target` FALSE on the item while the viewer is open | Every touch inside the viewer belongs to P50's arbitration, and a control inside the item would claim before any tracker was asked. A `GtkVideo`'s own controls are therefore not reachable, which is why the app puts a seek bar in the `chrome` property instead |
| How an app gets a tap | the signal `::double-tapped (double x, double y)` returning `gboolean`. TRUE means the app handled it and the zoom does not toggle | Video's double-tap-to-skip is the app's action and needs the tap's side of the picture, which is what `x` is for. A handled return is GTK's own shape for "the app got there first". The single tap is the chrome's and is not offered: an app that wants it has a button in the chrome |
| A viewfinder | one item, no neighbour, `position` 0 and a model of length 1. Paging is then dead by itself, because there is nothing either way | No property is needed for "one item", and the dismiss, the pinch and the chrome all still work |

## Pointer, touchpad and keyboard

| Input | What it does | Reason |
|---|---|---|
| Two-finger sideways scroll on a touchpad | pages as a touch, through the same tracker and the same decision. The offset grows by the scroll distance over the preset's horizontal base distance of 400, times `W + 12` | `touch-arbitration.md` § "Pointer, wheel and touchpad", the sideways row, and the preset unchanged |
| Two-finger downward scroll | dismisses as a touch, over the vertical base distance of 300 | The same table's reading of a scroll that has a begin and an end. The dismiss is the vertical gesture here, as scrolling is elsewhere |
| The kinetic tail of either | nothing | The same table. The fingers have left |
| Mouse wheel, plain | nothing. The viewer has no `allow-scroll-wheel` | P50 leaves the wheel to this spec. A wheel has no begin and no end, so paging by it needs a pause length the vocabulary does not hold — the reason `view-pager.md` gives, unchanged. `AdwCarousel` has the property TRUE by default (`adw-carousel.h:87-90`), which is one more thing hosting one would have brought |
| Ctrl and the wheel | one step of `zoom_key_step` per discrete step, about the pointer, M15. Clamped into [1, 4], no band | Defect D3's second half, and the pointer's zoom everywhere: a web browser, a map, GTK's own Ctrl bindings for stepped movement (`gtk/gtkscrolledwindow.c:894-899`). With Ctrl held the wheel means scale and nothing under it loses a scroll |
| Primary-button drag | nothing by default. With `allow-mouse-drag` TRUE it pages and dismisses as a touch | The property and the default of `AdwSwipeTracker` and of every Priel widget that has it |
| Secondary click, middle-button drag | nothing. The viewer has no context menu | `touch-arbitration.md`'s pointer table. The app's actions are in the chrome |
| Left, Right | at fit size, `viewer.previous` and `viewer.next`, mirrored in RTL. While zoomed, pan by 10 % of the width per press, clamped, no band | `AdwCarousel` binds the plain arrows for exactly this (`adw-carousel.c:1167-1188`) and this viewer may bind them because it hosts no scroller: the item takes no input and there is nothing inside to want them. Panning takes them while zoomed because then the picture is bigger than the screen and moving inside it is what the arrows mean |
| Up, Down | while zoomed, pan vertically by 10 % of the height. At fit size nothing | As above. At fit size there is nothing to move vertically, and the dismiss has its own key |
| Page Up, Page Down | `viewer.previous` and `viewer.next`, whatever the zoom | So paging always has a key, including while zoomed, where the arrows pan. `GtkNotebook`, `AdwTabView` and `AdwCarousel` all bind these two for the item before and after |
| Home, End | `viewer.first` and `viewer.last` | `AdwCarousel`'s bindings for the ends of its row |
| plus, equal, KP_Add · minus, KP_Subtract | `viewer.zoom-in` and `viewer.zoom-out` | The stock zoom keys everywhere, and the Photos viewer's (`demo-photos.c:1497-1509`). `equal` is on the same key as `plus` on most layouts, which is why every zoomable GTK app binds both |
| 0, KP_0 | `viewer.zoom-reset` | As above |
| Escape, BackSpace | `viewer.close` | Escape is what `AdwDialog` does (`adw-dialog.c:633`). BackSpace is what the Photos viewer adds and what a full-screen view that replaced a page should answer to |
| Tab | moves inside the viewer only, and the chrome is the only thing in it that takes focus. While the chrome is hidden there is nothing to reach | The focus is trapped while the viewer is open, "What it is". The item is not focusable because it takes no input |

Every binding is a class binding through `gtk_widget_class_add_binding_action`
(`gtkwidget.h:350`), in the bubble phase with local scope, so it answers when the focus is inside
the viewer. Nothing inside can swallow one, because the item takes no input and the chrome's
buttons use Space and Enter.

## Variants

| Variant | What changes | Reason |
|---|---|---|
| Dark | the backdrop, which is `--window-bg-color`. The dimming, the `.osd` chrome and every distance are the same | `.osd` is white on black in both schemes (`_colors.scss:291`), which is the point of it |
| High contrast | the counter and the caption take a 1 px `currentColor` ring. The buttons take theirs from stock `button.osd` (`_buttons.scss:121`) | The only treatment Adwaita gives an OSD surface, as the vocabulary says. Without it a 70 % black pill over a dark photograph has no edge |
| RTL | the first item is the rightmost: the tracker is reversed, so a positive `page` still means the item after, which now comes in from the left. The band is at the right-hand end. In the chrome the back button, the counter and the zoom buttons mirror as a `GtkCenterBox` does, and `go-previous-symbolic` mirrors because the theme has its `-rtl` form (`gtkicontheme.c:2196`). Left and Right swap | `AdwNavigationView` reverses its tracker in RTL and the viewer reads its own direction of text, as the pager does |
| Large text, 200 % | the counter pill is 124 × 44 and the caption's two lines grow with it (*measured:* 74 × 26 at 100 %). The buttons stay 34 × 34 and the icons 16 px, `-gtk-icon-size` being in pixels (*measured:* `button.osd.circular` is 34 × 34 at 100 % and at 200 %). Every distance, every commit distance and the 12 px gap are unchanged | A distance for the thumb does not depend on the font, as the row and the pager both have it. The caption may then cover a quarter of a short screen, which is what wrapping to two lines and ellipsising after them is for |
| Reduced motion | M1 and M9 only: no travel between the tile and the screen | See "Motion" |
| Animations off | every settle jumps, so M8 and M10 run inside the release handler | |
| No tile for the item | the hero is a crossfade in both directions, M1 and M9. A gallery scrolled away from the item, a viewer opened from a notification | The tile is asked for through a callback that may answer "none", so this is not a variant of the theme but of the moment |

The gate renders `dragging-away` in every variant with `dev/variants.sh all`.

## Meeting the others

Who gets a touch is decided in [touch-arbitration.md](touch-arbitration.md). This table says
where, and adds no rule.

| Touch | Result | Decided in |
|---|---|---|
| Mostly sideways at fit size, an item that way | paging. The picture does not move down | C22. V50 |
| Mostly downward at fit size | the dismiss. The picture does not move sideways | C23. V51 |
| An exact diagonal at fit size | the dismiss. The tie goes vertical | point 1. V53 |
| A two-finger vertical scroll at fit size | nobody. The viewer has no scroller and the dismiss reads a touchpad's scroll only along its own axis | point 1. V52 |
| Any direction while zoomed | the pan, which is the scrolling family and claims at the drag threshold | C24. V54 |
| A second finger before any claim | the pinch | C25. V55 |
| A second finger after a claim | nothing. The claim is never revised | point 1 |
| The viewer over a gallery that scrolls | the viewer. It covers the gallery, and the gallery's scroller is not under the touch at all | Nothing to decide: the overlay child takes the event first |
| The viewer over a navigation view | the viewer. No ancestor has a horizontal tracker, because the viewer is above the navigation view and not inside a page | C22, and "What it is", the second row |
| A touch cancel while the viewer owns the touch | M17 | point 7, the owner's cancel row, which it leaves to this spec |
| The system's back | `viewer.close`, by the app's hand | point 8's last row and the compositor's gesture on VibeOS |
| Haptics | `commit` at a dismiss, `limit` at a zoom limit, once per limit per gesture. Nothing else | point 8, and "Haptics" |
| Wheel, touchpad, mouse | see "Pointer, touchpad and keyboard" | "Pointer, wheel and touchpad" |

P58 tests **V50 to V55** as display tests. The vector table has no row for the pan handing its
surplus to paging, none for a pinch that catches a settling dismiss, and none for a touchpad's
downward scroll dismissing; P58 adds all three as display tests of its own, with the traces in
"Follow-ups".

## Where it may appear

| Place | The viewer | Reason |
|---|---|---|
| A picture, a video or a camera's preview, worth the whole screen, opened from a grid or a list | yes | The thing it exists for. The item is the content and everything else is in the way of it |
| A gallery of such items, paged sideways | yes | What the model is for |
| A document, a map or anything that is read rather than looked at | no. A scroll view inside a page | Those are panned and zoomed too, but they are not dismissed by a drag and they belong in the app's navigation, with a header bar and a title |
| Pages of an app, as a way to get between them | **never** | A picture that pages sideways looks like a pager and means something else: here sideways means "the next picture", and a page turn that removed the chrome and could be thrown off the bottom of the screen would be a trap. `AdwNavigationView` for depth, `PrielViewPager` for the top-level views |
| A row of cards or onboarding steps | no, `AdwCarousel` | Those keep every page mapped on purpose, have no zoom and are not dismissed |
| A sheet, a dialog or a popover | no | The viewer takes the whole window by construction and traps the focus. Two modal things at once have no order |

The API cannot enforce any of this, so the class description says it.

### Documentation paragraph

The class description of `PrielMediaViewer`, as it goes into the header:

> A full-screen viewer for one picture, video or camera preview at a time.
>
> Put a `PrielMediaViewer` in a [class@Gtk.Overlay] above everything else in the window, give it
> the [property@Priel.MediaViewer:model] your grid already uses and a function that makes a widget
> for one item, and call [method@Priel.MediaViewer.open_at] with the position that was tapped.
> Connect to [signal@Priel.MediaViewer::closed] and take the viewer out again.
>
> Use it for content that is worth the whole screen: a photograph, a video, a camera's preview.
> Never use it to get between the pages of an app — pages that are pushed and popped belong in an
> [class@Adw.NavigationView], the top-level views of a window in a [class@Priel.ViewPager], and a
> row of cards or onboarding steps in an [class@Adw.Carousel].
>
> A drag sideways goes to the next item, a drag down puts the item back where it came from, and a
> pinch or a double tap zooms. Every one of them also has a key, and zooming also has the two
> buttons in the viewer's own chrome, because a gesture is never the only way to reach anything.
>
> Set [method@Priel.MediaViewer.set_tile_func] so that an item can grow out of the thumbnail it was
> tapped on and go back into it. Without one the item fades in and out instead.
>
> The item takes no input: every touch inside the viewer belongs to the viewer. Put anything the
> app needs on top of the item, such as a seek bar or a share button, into
> [property@Priel.MediaViewer:chrome], which hides and comes back with the viewer's own chrome. To
> act on a double tap yourself, as a video player does to skip, handle
> [signal@Priel.MediaViewer::double-tapped] and return `TRUE`.
>
> For a video, wrap it in a [class@Gtk.GraphicsOffload] yourself. The viewer does not transform or
> clip an item while it is at rest or while it is being paged or zoomed, so offload survives; it
> is given up for the few hundred milliseconds of opening and closing, where GTK falls back on its
> own.

## API

One public class. `PrielMediaViewer` is a final `GtkWidget`, CSS name `media-viewer`, buildable,
and its `<child>` is the `chrome` property. No version macro is added before decision 0001.
The names follow the stock ones for the same thing: `model` and a create function as
`gtk_list_box_bind_model` takes them (`gtklistbox.h:265-267`), `position` as a `GListModel` counts,
`allow-mouse-drag` as `AdwSwipeTracker` has it.

| Member | Type | Default | Meaning |
|---|---|---|---|
| property **model** | `GListModel`, nullable | none | the items. Setting it closes the viewer if it is open |
| property **position** | `guint` | 0 | the item that shows. Set at rest it changes the item at once with no motion, M14's sibling without a gesture; set during a gesture or a settle it is the drop, M18. Out of range is a warning and no change |
| property **chrome** | `GtkWidget`, nullable | none | the app's widget across the bottom of the chrome: a seek bar, a share button. It hides and comes back with the viewer's own chrome |
| property **caption** | string, nullable | none | the text of the caption pill. NULL means no pill. The app sets it when `position` changes |
| property **zoom** | `double`, read-only | 1 | the zoom now, for an app that shows it. It changes every frame of a pinch |
| property **allow-mouse-drag** | `gboolean` | FALSE | whether a drag with the primary mouse button pages and dismisses, as `AdwSwipeTracker:allow-mouse-drag`. Applies from the next press. A touch and a touchpad work either way |
| property **tile-func** | — | none | not a property: set by `priel_media_viewer_set_tile_func`, because a function with a closure is not one. Answers the rect of the thumbnail for an item, in the viewer's coordinates, or FALSE for "none" |
| signal **closed** | `void` | | the dismiss or `viewer.close` has finished, M10. The app takes the viewer out of its overlay |
| signal **double-tapped** | `gboolean (double x, double y)`, run-last | | a double tap at that point in the viewer's coordinates. TRUE means the app handled it and the zoom does not toggle |
| action **viewer.close** | no parameter | | closes, with the hero if there is a tile. Always enabled |
| action **viewer.previous**, **viewer.next** | no parameter | | the item before and after. Each is enabled while there is one that way |
| action **viewer.first**, **viewer.last** | no parameter | | the ends of the model. Enabled while the viewer is not already there |
| action **viewer.zoom-in**, **viewer.zoom-out** | no parameter | | × and ÷ `zoom_key_step`. Each is disabled at the end of the range it points to |
| action **viewer.zoom-reset** | no parameter | | to fit. Disabled at fit |

```c
#define PRIEL_TYPE_MEDIA_VIEWER (priel_media_viewer_get_type ())

PRIEL_API
G_DECLARE_FINAL_TYPE (PrielMediaViewer, priel_media_viewer, PRIEL, MEDIA_VIEWER, GtkWidget)

/* The widget for one item, as GtkListBoxCreateWidgetFunc: a full reference. */
typedef GtkWidget *(*PrielMediaViewerCreateWidgetFunc) (gpointer item,
                                                        gpointer user_data);

/* The thumbnail the item grows out of, in the viewer's coordinates. FALSE: there is none. */
typedef gboolean (*PrielMediaViewerTileFunc) (guint            position,
                                              graphene_rect_t *rect,
                                              gpointer         user_data);

PRIEL_API GtkWidget  *priel_media_viewer_new                   (void);
PRIEL_API GListModel *priel_media_viewer_get_model             (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_bind_model            (PrielMediaViewer                 *self,
                                                                GListModel                       *model,
                                                                PrielMediaViewerCreateWidgetFunc  create_widget_func,
                                                                gpointer                          user_data,
                                                                GDestroyNotify                    user_data_free_func);
PRIEL_API void        priel_media_viewer_set_tile_func         (PrielMediaViewer         *self,
                                                                PrielMediaViewerTileFunc  tile_func,
                                                                gpointer                  user_data,
                                                                GDestroyNotify            user_data_free_func);
PRIEL_API void        priel_media_viewer_open_at                  (PrielMediaViewer *self, guint position);
PRIEL_API void        priel_media_viewer_close                 (PrielMediaViewer *self);
PRIEL_API gboolean    priel_media_viewer_get_open              (PrielMediaViewer *self);
PRIEL_API guint       priel_media_viewer_get_position          (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_set_position          (PrielMediaViewer *self, guint position);
PRIEL_API GtkWidget  *priel_media_viewer_get_chrome            (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_set_chrome            (PrielMediaViewer *self, GtkWidget *chrome);
PRIEL_API const char *priel_media_viewer_get_caption           (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_set_caption           (PrielMediaViewer *self, const char *caption);
PRIEL_API double      priel_media_viewer_get_zoom              (PrielMediaViewer *self);
PRIEL_API gboolean    priel_media_viewer_get_allow_mouse_drag  (PrielMediaViewer *self);
PRIEL_API void        priel_media_viewer_set_allow_mouse_drag  (PrielMediaViewer *self, gboolean allow_mouse_drag);
```

In a `.ui` file, where only the chrome can be built:

```xml
<object class="GtkOverlay">
  <property name="child">…the app's AdwNavigationView…</property>
  <child type="overlay">
    <object class="PrielMediaViewer" id="viewer">
      <property name="chrome">
        <object class="GtkBox">
          <child>
            <object class="GtkButton">
              <property name="icon-name">send-to-symbolic</property>
              <property name="action-name">win.share</property>
              <style><class name="osd"/><class name="circular"/></style>
            </object>
          </child>
        </object>
      </property>
    </object>
  </child>
</object>
```

Notes for the cases a table row cannot hold:

- **`bind_model` and not a `model` setter with a factory property.** The function is
  `gtk_list_box_bind_model`'s and `gtk_flow_box_bind_model`'s shape (`gtkflowbox.h:109-113`), and
  the gallery behind the viewer is nearly always a `GtkFlowBox` or a `GtkGridView` bound the same
  way, so the app writes one factory and uses it twice. `model` stays readable as a property so
  `GtkExpression` and a test can see it. A `GtkListItemFactory` would be the `GtkGridView` shape
  and what a libadwaita widget written today would offer: `model` and `factory` as two plain
  properties, and a viewer written whole in a `.ui` file. It cannot be offered. A factory is run
  through `gtk_list_item_factory_setup`, `_bind`, `_unbind` and `_teardown`, and those are private
  to GTK: the installed `gtklistitemfactory.h` declares `gtk_list_item_factory_get_type` and
  nothing else (*measured*, `:41-42`), and `GtkListItem` is `GDK_DECLARE_INTERNAL_TYPE` with no
  constructor (`gtklistitem.h:32`). Only GTK's own list widgets can run one, which is why
  `AdwComboRow` hands its factory to a `GtkListView` inside itself; the viewer has no list widget
  to hand one to, because it places its three items itself. So the create function is the only
  public shape there is, and Priel uses public API only. *The draft gave the cost of recycling as
  the reason; revised by Fable, 2026-12-10.* If GTK makes a factory drivable from outside, a
  `factory` property goes in beside `bind_model` and nothing here is in its way.
- **`priel_media_viewer_open_at` is a call and `open` a read-only property, not a settable one.**
  Opening takes a position, so one setter cannot do it; and `open` set to FALSE would be a close
  with no way to say whether the hero runs. `priel_media_viewer_close` closes with the hero; the
  viewer never disappears without it unless it is unmapped, M19. *Until 0.0.2 the call was `open` as
  well. Measured 2026-12-23: GJS and Vala have one name for both, `viewer.open` is the property in
  each, and neither could open a viewer.*
- **No `item` and no `position`-to-widget accessor.** The widget that shows is the app's own,
  made by its own function, and it lives for as long as the item shows. An app that needs it kept
  it when it made it.
- **What the app may do to the model at any time.** Everything. An item removed or inserted
  before `position` moves it, as a `GListModel` consumer must handle; the item that shows being
  removed is M18. The counter is read from the model's length at every change.
- **`position` during a settle** is the drop, M18, and not a second page turn: a spring towards
  an item the app has already left would show the person the wrong picture for a third of a
  second.
- **`zoom` is read-only.** A setter would be a zoom with no centre and no motion row. The three
  actions are the way in, and they are the keyboard path as well.
- **`tile-func` is not a property**, so a `.ui` file cannot set it. Neither can it set the create
  function; both are code either way, and the viewer is opened from code.
- **The chrome's own widget may take input** while the chrome is visible: it is not the item, and
  nothing in the viewer claims a touch that starts on a button inside the chrome before the
  button does. It is `can-target` FALSE with the rest of the chrome.
- **No `Ebb*` type, no distance and no velocity is public.**

The seam. `src/priel-media-viewer-private.h` puts a viewer into any row of the state table
without a touch: the eight values of the view, `position`, whether the chrome is visible, and a
tile rect. It reports the view, which gesture owns the touch, whether each direction would be
claimed for a touch now, the haptics that have fired for the current touch, and the running
animation with its parameters. Tests read the announcement through the hook of
`priel_announce ()`. How a test file reaches the seam is P58's code.

## Accessibility

| Decision | Value | Reason |
|---|---|---|
| Role of the viewer | `GTK_ACCESSIBLE_ROLE_GROUP`, with `GTK_ACCESSIBLE_PROPERTY_MODAL` TRUE while it is open, and `GTK_ACCESSIBLE_PROPERTY_LABEL` *Media viewer* | It is not a dialog — `AdwDialog` is, and it is a window-like thing with a title and buttons. A labelled group that says it is modal is what a screen reader needs to know: there is a thing in front, and nothing behind it is reachable |
| Role of the item | the app's. A `GtkPicture` is `GTK_ACCESSIBLE_ROLE_IMG` (*measured:* 20) and carries its own `alternative-text` (`gtkpicture.h:95-98`) | The item is the content and the app knows what is in it. The viewer may not name someone else's picture |
| The counter | `GTK_ACCESSIBLE_ROLE_PRESENTATION` on the label, and the same text in the viewer's `GTK_ACCESSIBLE_PROPERTY_DESCRIPTION` | As a label it would be read as a second thing on the screen, after the picture; as the group's description it is read with the group, which is where "where am I in this gallery" belongs. And it is then there while the chrome is hidden, which is most of the time |
| The caption | a plain label, read as itself | The app wrote it for people to read |
| Focus | trapped inside the viewer while it is open, and back where it was at `::closed` | "What it is". `GTK_ACCESSIBLE_PROPERTY_MODAL` says it and the trap enforces it |
| Announcement, the item changed | "%u of %u" with the new position, through `priel_announce ()` on the viewer, `GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM`, at M8 and after `viewer.previous`, `viewer.next`, `viewer.first` and `viewer.last` | Medium is polite, as `AdwToastOverlay` uses it and as the pager and the pane do. The position is what changed; what is in the new picture is the item's own name, which the screen reader reads next because the item is new |
| Announcement, the zoom changed | "Zoom %d %%", rounded, at M12, M13, M14 and M15 | A zoom has no visible number anywhere, so without it the only feedback is the picture, which is exactly what the person using a screen reader cannot see. At the limits it is how "no further" arrives |
| Not announced | opening (the item is new and is read as the focus arrives), a cancel (M11, M17), a drop (M18), closing (the focus going back says it), a gesture while it runs | A cancel and a drop changed nothing the person asked for. Announcing every frame of a pinch would be unusable |
| Keyboard, every gesture | paging: Left, Right, Page Up, Page Down, Home, End. Dismiss: Escape, BackSpace. Zoom: plus, minus, 0, and Ctrl with the wheel. Pan: the arrow keys while zoomed. Double tap: it is `viewer.zoom-in`'s and `viewer.zoom-reset`'s range, reachable by key | No gesture in the viewer is without a key, which is the rule a gesture-only path would break. The full map is "Pointer, touchpad and keyboard" |
| Accessible actions | all eight widget actions. GTK exports a widget's own actions as accessible actions (`add_muxer_actions`, `gtk/a11y/gtkatspiaction.c:844`) | They are widget actions already. Only enabled actions without a parameter are exported, which is why each takes none |
| Touch targets | the three buttons are 34 px, which is `%circular_button`'s minimum (`_buttons.scss:314-315`) over `button.osd`'s 32 (`:114-115`) | The vocabulary has no minimum size for a touch target and says what stands in for one: "Adwaita's own answer is the 34 px button" (`adwaita-vocabulary.md`, the composer's notes; `composer.md` finding 6, `filter-chip.md` finding 3). So 34 px is not an exception the viewer makes. It is the size of the header bar's back button the same thumb pressed to get here, and a larger OSD button would be a new look value for one widget that covers more of the picture. The HIG's rule is that a gesture is never the only way, and the button existing meets it. *The draft's reason was that the gesture is the touch path and the buttons are the pointer's. That is not so: the zoom buttons stay on a phone for the hand that cannot pinch, and for that hand they and the double tap are the touch path; revised by Fable, 2026-12-10.* Whether 34 px is enough under a thumb at the top corners of a 740 px screen is the device review's, as it is for the composer, and if it is not, the answer is one touch-target value for all of Priel in the vocabulary and not a larger button here |
| Reduced motion, animations off | the two columns of the motion table | |
| High contrast, RTL, large text | "Variants" | |

Strings, gettext domain `priel`:

| msgid | German | Where |
|---|---|---|
| `%u of %u` | `%u von %u` | the counter and the announcement. Already in `po/de.po:968` from the Photos app |
| `Close` | `Schließen` | the back button's tooltip and accessible label. Already in `po/de.po:986` |
| `Zoom In` | `Vergrößern` | the zoom-in button's tooltip and accessible label |
| `Zoom Out` | `Verkleinern` | the zoom-out button's |
| `Media viewer` | `Medienbetrachter` | the viewer's accessible label |
| `Zoom %d %%` | `Zoom %d %%` | the zoom announcement |

P58's a11y tests assert the role and the modal property, the trap and the return of the focus,
the counter as the description with the chrome hidden, the text and priority of the announcement
at M8 and after each of the four paging actions, the zoom announcement at each of M12 to M15, the
absence of an announcement for M11, M17, M18 and the open, the enabled state of all eight actions
at the first item, in the middle, at the last and at each zoom limit, and the buttons' 34 px with
the text scale doubled.

## No Retirement section

The viewer composes stock pieces an app could compose itself — a picture, two buttons, two labels
and a backdrop — so there is nothing for libadwaita to ship in its place; what libadwaita lacks is
the gesture arbitration between paging, dismiss, pan and pinch, and that is Priel's own subject
(`touch-arbitration.md`), not a widget waiting to be upstreamed. If libadwaita ever does ship a
full-screen media viewer, the answer is A8's: this file becomes a report and the class goes, and an
app that used it changes the type name and its one `bind_model` call.

## Follow-ups for other phases

These are outside this file and are in the P57 report:

- **P58, the files.** `src/priel-media-viewer.{c,h}`, `src/priel-media-viewer-private.h`,
  `src/stylesheet/media-viewer.css` and its line in `src/priel.gresource.xml`,
  `src/priel-media-viewer.c` into `po/POTFILES.in`, and the four new strings into `po/de.po`.
- **P58, the preset.** Six new fields in `priel_adwaita_preset ()`: `dismiss_arm_px` 144,
  `dismiss_fade_px` 288, `zoom_max` 4, `zoom_double_tap` 2.5, `zoom_key_step` 1.5 and
  `zoom_band` 0.25. Nothing existing changes, and `band_arm_px` stays the refresh view's alone.
- **P58, the Photos app.** Eleven deviations, each listed under "Findings", to be fixed by
  switching `DemoCanvas` out for the widget. Its seam (`demo_photos_get_parts`) and the tests of
  `tests/demo-photos-viewer.c` keep their meaning: `viewer_zoom`, `viewer_index`,
  `chrome_visible` and `viewer_settled` are all readable from the widget's own seam.
- **P58, the vectors.** V50 to V55, and the three display tests "Meeting the others" adds: the
  pan handing its surplus to paging (zoomed to 2.5, panned to the limit, then 200 px more
  sideways in one drag), a pinch that claims while a dismiss settles (the trace of V51 released
  at 100 px, then two fingers 50 ms later), and a touchpad's downward scroll of more than 144 px
  dismissing.
- **P58, the reftests.** The test files `tests/reftests/media-viewer/<state>.ui` sit beside the
  references and are wired as the view-pager's are (`tests/meson.build:348-364`), per state,
  `ltr` and `rtl`, at 360 × 740. A change to a reference is a change to `gen-ref.py`.
- **P58, the tile callback.** `canvas_tile_rect` of the Photos app
  (`demo-photos.c:1401-1414`) is the reference implementation of `PrielMediaViewerTileFunc`,
  including the intersection with the viewer's own rect that makes a tile scrolled off screen
  answer FALSE.
- **P63, the pointer.** The viewer gives the plain wheel no property, so the "Pages" column of
  P50's pointer table is "never" for a wheel here. Ctrl with the wheel is a row that table does
  not have: it is a zoom, which the table has no column for. P63 adds the column or records that
  zoom is outside it.
- **P50, defect D3.** Closed by this file: visible zoom buttons in the chrome at every size, plus
  Ctrl with the wheel. P50's defect table and its row for "the viewer's pinch" (line 586) are
  updated by whoever next edits that file; this file does not touch it.
- **P50, the vector table.** It has no row for the pan-to-paging handoff, for a pinch catching a
  settle, or for a touchpad dismiss. The three display tests above cover them; a V row each would
  be better and is P50's to add.
- **P64, P65, the demo.** `demo.md` describes the Photos viewer as the app's own canvas. After
  P58 it is this widget, and the scene's description changes with it.
- **P66, on the device.** The 144 px commit distance on a whole screen with a thumb, the fade
  over 288 px, the shrink to 0.8, the band at 4× and at fit and its extent of a quarter, one
  `limit` per limit per pinch and none for the limit a pinch begins on, the `commit` at a dismiss,
  and the 34 px OSD buttons under a thumb.
- **P73, P82, P83.** The Photos app's tile press values (`--priel-press-scale`, `-dim`,
  `-duration`) are the tile's and not the viewer's; the hero reads a tile rect and changes
  nothing about how a tile looks.
- **The brief of P57.** Its point 3 names the swipe row's max(72 px, 35 %) as the nearest
  precedent for the dismiss; this file takes 144 px as a preset field of its own,
  `dismiss_arm_px`, with the reason under "Geometry". Its gate renders at `tests/render`'s default of 320 × 120 and the
  references are measured at 360 × 740, so each reference sets its own size.

## Findings

1. The viewer owns its paging. No stock widget that has a position can hold a model's items and
   leave the zoom and the pan to someone else ("Paging: who owns the mechanism").
2. `AdwCarousel` is not hosted, and the reasons are measured: it holds widgets and not pages, its
   spring is (1, 0.5, 500), its spacing is 0, it is final, it binds the plain arrows and
   `allow-scroll-wheel` is TRUE (same section).
3. There is no full-screen presentation in libadwaita: `AdwDialogPresentationMode` has three
   values and none of them is one ("What it is").
4. The viewer is a widget that takes the focus, traps it, marks itself modal and binds Escape —
   four things an `AdwDialog` would have brought (same section).
5. The item takes no input, so a `GtkVideo`'s own controls are unreachable inside the viewer and
   an app must put a seek bar in `chrome` ("What it shows").
6. Graphics offload survives paging and zooming and is given up for the opening and the closing,
   where GTK falls back by itself (same section).
7. Six new preset values: `dismiss_arm_px` 144, `dismiss_fade_px` 288, `zoom_max` 4,
   `zoom_double_tap` 2.5, `zoom_key_step` 1.5, `zoom_band` 0.25. No new CSS variable, no new colour, radius, opacity or duration.
8. The zoom band is on the ratio and not on a distance, with the preset's 0.55 in front and an
   extent of a quarter, so its caps are 5 and 0.8 ("Zoom").
9. The commit distance of the dismiss is 144 px and not the swipe row's max(72 px, 35 %), against
   the brief's suggestion, and it is a field of its own and not the refresh view's ("Geometry").
10. The viewer binds eleven keys and eight actions, more than any other Priel widget, because
    every one of its four gestures needs a key path ("Pointer, touchpad and keyboard").
11. The counter is the viewer's accessible description and not a label a screen reader reads, so
    the position is available while the chrome is hidden ("Accessibility").

Where the Photos viewer deviates from this file, for P58 to fix:

| # | Photos does | This file says |
|---|---|---|
| 1 | `max (72, H × 0.2)` for the dismiss, 148 px at 740 | `dismiss_arm_px`, 144 px at every size |
| 2 | the backdrop fades over `H × 0.6`, 444 px | `dismiss_fade_px`, 288 px |
| 3 | the backdrop is black at alpha `t` | `--window-bg-color` over `--shade-color` |
| 4 | `page` commits at `W × 0.33`, 119 px at 360 | `ebb_is_armed`, max(72 px, 35 %), 126 px at 360 |
| 5 | velocities in px/ms (0.5 and 0.6) | the preset's `flick_velocity`, 300 px/s |
| 6 | `resist()`, a linear third past a limit | `ebb_rubber_band`, the vocabulary's curve |
| 7 | the zoom snaps to fit below 1.05 | within 0.001 of 1, the spring's epsilon |
| 8 | no haptic at a zoom limit | `limit`, once per limit per pinch |
| 9 | the chrome is forgotten after a page turn | it comes back if it was visible |
| 10 | the chrome animates from C over 200 ms with `ADW_EASE` | a CSS transition on `$ease-out-quad` |
| 11 | the tap window is 400 ms and the chrome toggle fires after 300 ms | one `gtk-double-click-time` for both |

New rows for `adwaita-vocabulary.md` § Additions, added by this file: `dismiss_arm_px` 144,
`dismiss_fade_px` 288, `zoom_max` 4, `zoom_double_tap` 2.5, `zoom_key_step` 1.5, `zoom_band` 0.25.

## Decisions for sign-off

1. **A widget in a `GtkOverlay` above the app's navigation view.** Not a dialog, not a
   presentation of its own, not a pushed page. It takes the focus, traps it, says it is modal and
   binds Escape itself.
2. **The viewer owns its paging.** No `AdwCarousel` and no `PrielViewPager`. It keeps one offset
   and at most three items, `W + 12` px apart. The release decision is `ebb_settle_direction`,
   shared with every other Priel gesture.
3. **A pan at the picture's horizontal limit becomes a page turn in the same gesture,** 1:1, with
   no second claim. Paging claims again from the next touch once the picture is back at fit.
4. **The dismiss commits at 144 px,** the preset's `dismiss_arm_px`, or at the preset's flick. The
   picture follows the finger on both axes and shrinks to 0.8, `AdwFloatingSheet`'s `MIN_SCALE`.
5. **The backdrop fades from `--window-bg-color` to `--shade-color` over 288 px,** twice the
   commit distance, so it is half way at the commit and finished inside a thumb's travel.
6. **Zoom from fit to 4×,** double tap to 2.5×, keys and buttons in steps of 1.5. The band is on
   the ratio, the vocabulary's curve with its 0.55 and an extent of a quarter, so it resists from
   the first moment and reaches 5 and 0.8. The zoom goes back to fit when the item is paged away.
7. **The chrome is a back button, a counter, two zoom buttons and an optional caption and app
   bar,** all `.osd`. It hides while a gesture moves the picture and comes back at rest if it was
   visible; the zoom buttons, keys and wheel leave it as it is. No timer.
8. **Zoom buttons at every size and Ctrl with the wheel,** which closes P50's defect D3. No
   gesture in the viewer is without a key.
9. **One spring for every settle:** the navigation spring, clamp TRUE, over a progress that lerps
   the whole view. Nothing in the viewer takes longer than 293 ms.
10. **Reduced motion changes M1 and M9 only:** the picture no longer travels between the tile and
    the screen. Every other motion is a finger or a spring finishing one.
11. **Two haptics:** `commit` at the release that dismisses, `limit` once per zoom limit per
    pinch, and none for the limit a pinch begins on. Nothing at an end, at a page turn or at
    144 px.
12. **Any widget is an item,** through `bind_model` with a create function, and the item takes no
    input. A `GtkListItemFactory` cannot be run through public GTK API. A video's offload is the
    app's to set up, and the viewer promises not to break it.
13. **The API:** `model` with `bind_model`, `position`, `chrome`, `caption`, read-only `zoom`,
    `allow-mouse-drag`, a tile function, `::closed`, `::double-tapped`, and eight actions. No item
    accessor, no zoom setter, no public distance.

The device review of P66 checks 4, 5, 6 and 11 by feel on the 6T. Decision 4's distance has
the refresh view's number and not its field, so the review can tune either without moving the
other. Decision 8's buttons are Adwaita's 34 px because the vocabulary has no touch-target size,
not because no thumb is expected on them: the review checks them under a thumb as well.


Signed off: 2026-12-10 (orchestrating session, by delegation per 0008: all thirteen as recommended after the Fable revision; decisions 4, 5, 6, 8 and 11 go to the device review in P66)
