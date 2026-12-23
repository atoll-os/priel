# Priel Demo, specified

The spec for `eu.jumplink.PrielDemo`. P11 built the shell from its first version, and P22 builds
the app described here and the screenshots. Neither chooses a layout, a margin, a sample text or a
caption. A gap here means stop and report.

Written 2026-11-24 by `paid-opus` with Fable (plan phase P10). Values come from
[adwaita-vocabulary.md](adwaita-vocabulary.md). Every layout below ran as a throwaway mock under
`headless-run` at the three sizes, in German and at 200 % text, before it was written down. Numbers
marked *measured* come from those runs.

Revised 2026-11-26 by Fable, after Pascal used the demo on the OnePlus 6T (360 px wide). The first
version had six scenes behind a sidebar, one behaviour per scene. Pascal asked for one list with
every behaviour active at once, an introduction inside the app, and a settings dialog. The reason
this file gives for it: in an app the same row is tapped, swiped, pressed and scrolled by the same
finger, and six separate scenes never showed whether the widgets get along. What the revision
changed is listed under [Decisions for sign-off](#decisions-for-sign-off), items 12 to 23.

What this file does not decide is the look and motion of the three Priel widgets. Those belong to
[swipe-bin.md](swipe-bin.md), [context-bin.md](context-bin.md) and
[refresh-view.md](refresh-view.md). This file decides what surrounds them.

## Structure

One window, one list of messages, and one page behind each message.

```
AdwApplicationWindow
└ AdwNavigationView
  ├ AdwNavigationPage "Priel Demo", the root
  │ └ AdwBottomSheet                       bottom bar and sheet: Things to Try
  │   └ content: AdwToolbarView.view, top bar AdwHeaderBar
  │     └ AdwToastOverlay                  margin-bottom bound to bottom-bar-height
  │       └ PrielRefreshView
  │         └ GtkScrolledWindow, no horizontal scrolling
  │           └ AdwClampScrollable
  │             └ GtkListView.message-list
  │               └ row → PrielContextBin → PrielSwipeBin → content
  └ AdwNavigationPage, pushed: one message
```

| Decision | Value | Reason |
|---|---|---|
| Container | `AdwNavigationView`, the list on its root page | A list that opens a message is where these gestures meet in an app. See the next paragraph |
| Row nesting | row, context bin, swipe bin, content | The second form in [context-bin.md](context-bin.md) and decision 19 of [swipe-bin.md](swipe-bin.md): the menu belongs to the whole row and points at a widget that does not slide |
| Refresh view | around the scrolled window | Its `child` is "usually a `GtkScrolledWindow` or something that holds one" (`refresh-view.md`, API) |
| List width | `AdwClampScrollable` at its defaults (600sp, tightening from 400sp) | The HIG asks for clamped content. Unclamped, a row in the default window is 1000 px wide: sender and time sit 900 px apart, and the swipe threshold of 35 % is a drag of 350 px. *Measured* list width: 360 px at compact, 592 px at medium, 600 px at wide. At 200 % text 360, 800 and 968 px |
| Toasts | one `AdwToastOverlay` on the root page, its `margin-bottom` bound to `AdwBottomSheet:bottom-bar-height` | libadwaita's demo binds the same property (`adw-demo-page-bottom-sheets.ui:20`). *Measured:* a toast ends 24 px above the bar |
| Page transition | `AdwNavigationView`'s own | No motion of our own in the shell |
| Start | the list at rest with all three widgets and 1,000 messages, rows 1 to 12 the data set | What a person gets is what the first screenshot shows |

**Why the list can sit in a navigation view.** The first version avoided every navigation ancestor.
Its shell was an overlay split view, because a collapsed `AdwNavigationSplitView` would have made
each scene a pushed page, and a pushed page pops on the same movement that opens a row's start
side. That argument was about pushed pages. Here the list is the root page, and a root page keeps
both sides under each arbitration rule of P07:

- Rule 1, navigation outranks row actions. The check runs per touch and asks whether the page has
  `can-pop` and a previous page (decision 0001). The root has no previous page.
- Rule 2, row inside and navigation from the edge. On the root page the navigation view reports a
  single snap point (`adw_navigation_view_get_snap_points`, `adw-navigation-view.c:2240`: no
  previous and no next page), and `AdwSwipeTracker` denies a sequence whose first and last snap
  point are the same (`adw-swipe-tracker.c:720`). The edge belongs to nobody.
- Rule 3, first mover. The row's is the only horizontal tracker that can begin.

The pushed page has no swipe row, on purpose, as before. That conflict is studied in the P07
prototype and shows up in a real app in Curlew.

**Why not a split view with the message beside the list.** At the default size nothing would be
pushed, so the push and the back swipe, which the demo measures, would exist only below a
breakpoint. The list would also need a selection, which changes the row.

### Who takes which touch

All of this is on one row now, which is the point of the revision. Each widget's spec owns its
thresholds. This table only says who ends up with the touch.

| Touch | Taken by | Result |
|---|---|---|
| Tap on a row | the list view | the row is activated and its message is pushed |
| Horizontal drag on a row | `PrielSwipeBin` | the start or the end action |
| Vertical drag | the scrolled window | the list scrolls |
| Downward drag with the list at its top | `PrielRefreshView` | a refresh |
| Press and hold on a row | `PrielContextBin` | the row's menu, at the press point |
| Drag or tap on the bottom bar | `AdwBottomSheet` | Things to Try opens |
| Horizontal drag on a message page | `AdwNavigationView` | back to the list |

A touch that a widget claims never activates the row: not a swipe, not a pull, not a long press.
The specs imply it and none of them tests it together with the other two. P22 tests it, and a
failure there is a defect of the widget, reported and fixed in `src/`, never worked around in the
demo.

The bottom sheet does not compete with the list. Its tracker accepts a drag only where the bar or
the sheet is (`adw_bottom_sheet_get_swipe_area`), so a pull or a scroll that starts on a row never
reaches it.

### Header bars

The root page: `AdwHeaderBar` in the default flat style on an `AdwToolbarView` with the style class
`.view`, so the list and its header bar share the view colour, as in Files.

| Place | Widget | Reason |
|---|---|---|
| Title | `AdwWindowTitle` "Priel Demo" | The app's name, as on any root page |
| Start | `GtkButton`, `view-refresh-symbolic`, tooltip "Refresh", German "Aktualisieren", action `win.refresh` | The gesture is never the only way. At the start, so the end holds the primary menu alone, where the HIG puts it |
| End | `GtkMenuButton`, `open-menu-symbolic`, `primary` TRUE, tooltip "Main Menu" | HIG, primary menus |

The Refresh button is visible, and its action enabled, only while Pull to Refresh is on in
[Preferences](#preferences). Without the refresh view nothing can show that a refresh is running,
and a second progress indicator for that case would be look this spec does not own.

The message page: `AdwHeaderBar` with the automatic back button and the sender as the page title.
It has no menu button. A primary menu belongs to the root view.

*Measured:* the header bar is 46 px tall and the list starts at x = 0, y = 46 at compact, where it
started in the first version. The traces in `bench/traces/` keep hitting the rows they were
recorded on: their touches stay between y = 200 and y = 600 on a surface of 360 × 740, and the
bottom bar starts at y = 694.

### Primary menu

| Section | Item | German | Action |
|---|---|---|---|
| 1 | _Record Measurements | _Messung aufzeichnen | `win.probe`, a check item |
| 1 | _Inspector | I_nspektor | `app.inspector` |
| 1 | A_daptive Preview | A_daptive Vorschau | `window.adaptive-preview` |
| 2 | _Preferences | _Einstellungen | `app.preferences` |
| 2 | _Keyboard Shortcuts | _Tastenkürzel | `app.shortcuts` |
| 2 | _About Priel Demo | _Info zu Priel Demo | `app.about` |

Inspector, Adaptive Preview and the second section are libadwaita's demo menu, built the way that
demo builds them: `app.inspector` calls `gtk_window_set_interactive_debugging`, and
`window.adaptive-preview` is a widget action on the window class that flips
`AdwApplicationWindow:adaptive-preview`. Preferences, Keyboard Shortcuts and About are the HIG's
standard last section, in its order.

### Keyboard

| Keys | Does | Source |
|---|---|---|
| F1 | opens and closes Things to Try | HIG standard shortcuts, Help |
| F10 | opens the primary menu | HIG, Menu. GTK does it for a `primary` menu button |
| Ctrl+, | Preferences | HIG |
| Ctrl+? | shortcuts dialog (`AdwShortcutsDialog`) | HIG |
| Ctrl+W, Ctrl+Q | close the window, quit | HIG |
| Enter | opens the focused message | `GtkListView`, `list.activate-item` |
| Alt+Left | back from a message | built into `AdwNavigationView` |
| Escape | back from a message, or closes Things to Try | built into `AdwNavigationView` (`pop-on-escape`) and `AdwBottomSheet` |
| Menu key, Shift+F10 | the focused row's context menu, while Context Menu is on | GTK's menu shortcut |
| Delete | deletes the focused row | Files |
| Ctrl+Z | Undo while the toast shows | HIG, Undo |
| Ctrl+R, F5 | refresh, while Pull to Refresh is on | HIG, Reload. The concept asks for both |

The shortcuts dialog lists exactly these rows in two sections: General (F1 to Ctrl+Q) and Messages
(the rest). German: Allgemein, Nachrichten.

### About

`AdwAboutDialog` filled from the metainfo. Application name "Priel Demo", developer name as in
the metainfo, licence MIT, website and issue tracker from the metainfo URLs.

## Window

| Decision | Value | Reason |
|---|---|---|
| Class | `AdwApplicationWindow`, title "Priel Demo" | libadwaita's demo |
| Default size | 1000 × 700 | Flathub's ceiling, so the default window is the first screenshot |
| Minimum size | 360 × 294 (`width-request`, `height-request`) | HIG, Scaling and Adaptiveness. Files uses the same pair. *Measured:* the layout's own minimum width stays 360 px in both languages and at 200 % text |
| Breakpoint | none | Nothing collapses. The clamp narrows the list, the navigation view is the same at every width, and the sheet is full width by default. The first version's `580sp` was its sidebar plus 360 px |
| Wide | 1000 × 700 | the list 600 px wide, centred |
| Medium | 800 × 600 | the list 592 px wide. Fits GNOME's smallest desktop of 1024 × 600 |
| Compact | 360 × 700 | the list fills the width and has 608 px between header bar and bottom bar, eight rows. The width of the 6T and of the HIG's phone |

The plan's `--size 360x740` runs are the compact layout with the window filling the monitor. For a
screenshot with its shadow the monitor has to be larger than the window. *Measured:* `window-matte`
refuses a window that fills the monitor.

The spec adds one command-line switch to P11's list: `--size=<width>x<height>` sets the default
size. Without it no script can produce the three sizes.

## The list

### The message row

The row is the same with any combination of widgets around it. With all three switched off it is
built from stock widgets only, and it is pixel for pixel the row of the full list.

```
GtkListView.message-list, model GtkNoSelection, single-click-activate
└ row
  └ [PrielContextBin, if Context Menu is on]
    └ [PrielSwipeBin, if Swipe Actions is on]
      └ GtkBox.message, horizontal
        ├ AdwAvatar, size 32, text = sender, show-initials, valign center
        └ GtkBox, vertical, spacing 3, hexpand, valign center
          ├ GtkBox, horizontal, spacing 6
          │ ├ GtkLabel sender, xalign 0, hexpand, ellipsize end
          │ └ GtkLabel time, xalign 1, classes .caption .dimmed .numeric
          ├ GtkLabel subject, xalign 0, ellipsize end
          └ GtkLabel preview, xalign 0, ellipsize end, one line, classes .caption .dimmed
```

An unread message puts `.heading` on the sender and the subject. Nothing else marks it.

The demo's stylesheet has two rules and no others:

```css
.message-list > row { padding: 0; }
.message-list > row .message { padding: 8px 12px; border-spacing: 12px; }
```

These are the numbers of `.rich-list` (`_lists.scss:103`), moved from the row to the content. A
swipe backdrop has to reach the row's edges, so the padding cannot stay on the row. libadwaita does
the same for `.navigation-sidebar` rows that carry a context menu. *Measured:* 0 differing pixels
against a stock `.rich-list` list at 800 × 600. P11 keeps that comparison as a reftest.

*Measured:* a row is 75 px tall at 100 % text and 128 px at 200 %. Nothing sets a height. At 200 %
and 360 px the sender is cut off before the time is, and no text is clipped.

Rows can be activated (`GtkListItem:activatable`), and the list view has `single-click-activate`
TRUE. A row that navigates opens on one click or one tap, as an activatable row in a boxed list
does. Without the property a `GtkListView` row is activated by a double click only
(`gtklistfactorywidget.c:423`), and a tap does nothing. The property also selects on hover, which
means nothing with `GtkNoSelection`.

Accessible name of a row: `GtkListItem:accessible-label` is "%s, %s" with sender and subject. An
unread row also gets `accessible-description` "Unread", German "Ungelesen", because bold type alone
is state that can only be seen.

Nothing is saved. Every start begins with the 1,000 messages and every switch in Preferences at
its default.

## Content

One data set, fictional, CC0. The setting is an island in the Wadden Sea, where a Priel is. No
sender is a real person or a real organisation, and no place is named.

The demo's clock is fixed at Thursday, 19 November 2026, 10:00. The time column never reads the
real clock, so a screenshot taken next year matches. Times use the 24-hour clock in both languages.
For rows 1 to 10 the time column is the string in the table, translated like any other. From row
11 on it is a date, formatted with the translatable formats "%-e %b" (German "%-e. %b") and
"%-e %b %Y" (German "%-e. %b %Y") for a year other than 2026.

| # | Unread | Sender | Subject | Preview | Time |
|---|---|---|---|---|---|
| 1 | yes | Harbour Office | Berth 12 is free again | The dredger left this morning, so you can bring the boat back after high water. | 09:41 |
| 2 | yes | Wiebke Tamsen | Mudflat walk on Saturday | Low water is at 14:20, so we set off from the old jetty at noon. Bring boots. | 09:12 |
| 3 | yes | Island Ferry | Timetable change from Monday | The 07:15 crossing leaves ten minutes earlier until the end of the month. | 08:30 |
| 4 | | Okke Brodersen | Your bike is ready | New chain and both brake cables. Pick it up whenever the shop is open. | Yesterday |
| 5 | yes | Bird Station | Ringing count for October | We ringed 212 waders last month, more than in any October so far. | Yesterday |
| 6 | | Maren Ipsen | Recipe for the tea bread | Here it is at last. Soak the fruit overnight, the rest takes ten minutes. | Tuesday |
| 7 | | Island Library | A book is waiting for you | ‘The Weather at Sea’ is at the desk until Friday. | Monday |
| 8 | | Fenja Lorenzen | Choir practice moved | The hall is being painted, so we sing in the boathouse this week. | Sunday |
| 9 | | Lighthouse Society | Volunteers for the open day | We still need two people for the stairs and one for the lamp room. | Saturday |
| 10 | | Jorrit Feddersen | Photos from the regatta | Forty pictures, most of them sharp. Yours is the one with the red sail. | Friday |
| 11 | | Seal Station | Two pups back at sea | Both swam straight for the sandbank. The photos are on the notice board. | 12 Nov |
| 12 | | Hauke Detlefsen | Key for the boat shed | It hangs behind the barometer again. Please lock up when you leave. | 11 Nov |

German:

| # | Sender | Subject | Preview | Time |
|---|---|---|---|---|
| 1 | Hafenamt | Liegeplatz 12 ist wieder frei | Der Bagger ist heute Morgen abgezogen, du kannst das Boot nach Hochwasser zurückbringen. | 09:41 |
| 2 | Wiebke Tamsen | Wattwanderung am Samstag | Niedrigwasser ist um 14:20, wir gehen also mittags an der alten Brücke los. Stiefel mitbringen. | 09:12 |
| 3 | Inselfähre | Fahrplanänderung ab Montag | Die Fähre um 07:15 legt bis Monatsende zehn Minuten früher ab. | 08:30 |
| 4 | Okke Brodersen | Dein Fahrrad ist fertig | Neue Kette und beide Bremszüge. Hol es ab, wann immer der Laden offen ist. | Gestern |
| 5 | Vogelwarte | Beringungszahlen für Oktober | Wir haben im letzten Monat 212 Watvögel beringt, mehr als in jedem Oktober zuvor. | Gestern |
| 6 | Maren Ipsen | Rezept für das Teebrot | Hier ist es endlich. Die Früchte über Nacht einweichen, der Rest dauert zehn Minuten. | Dienstag |
| 7 | Inselbücherei | Ein Buch liegt für dich bereit | „Das Wetter auf See“ liegt bis Freitag an der Ausleihe. | Montag |
| 8 | Fenja Lorenzen | Chorprobe verlegt | Der Saal wird gestrichen, wir singen diese Woche im Bootshaus. | Sonntag |
| 9 | Leuchtturmverein | Freiwillige für den Tag der offenen Tür | Uns fehlen noch zwei Leute für die Treppe und jemand für den Lampenraum. | Samstag |
| 10 | Jorrit Feddersen | Fotos von der Regatta | Vierzig Bilder, die meisten scharf. Deins ist das mit dem roten Segel. | Freitag |
| 11 | Seehundstation | Zwei Heuler wieder im Meer | Beide sind direkt zur Sandbank geschwommen. Die Fotos hängen am Schwarzen Brett. | 12. Nov |
| 12 | Hauke Detlefsen | Schlüssel für den Bootsschuppen | Er hängt wieder hinter dem Barometer. Bitte schließ ab, wenn du gehst. | 11. Nov |

The avatar takes its colour and initials from the sender, so the German list has other colours.
That is `AdwAvatar`'s behaviour and stays.

### The long list

Pascal, 2026-11-26: the app starts with every feature on, so Long List is on by default and preset 0
holds the thousand rows. Drag with Mouse and Reduced Motion stay at Adwaita's defaults.

With Long List on, the list has 1,000 rows. Rows 1 to 12 are the data set. Row 13 and every later
row repeats the data set in order, as read, with a date that goes back one day per row from 10 Nov
2026. Row 326 is 1 Jan 2026 and row 1,000 is 27 Feb 2024, so from row 327 on the year shows. A
screenshot taken anywhere in the list tells where it is.

Switching Long List on or off loads the list again as shipped, the twelve or the thousand.
Deletions and received messages are dropped, and a toast that still shows is dismissed.

With the three widgets off it measures the platform: touch to present, frame pacing during a fling
and its settle, and the position jump when a finger catches the list in flight.

## What the list does

### Swipe a row

Each row's content sits in a `PrielSwipeBin`.

| Side | Action | Role | Dismisses | Icon | Menu item | German |
|---|---|---|---|---|---|---|
| start | Mark as Read, or Mark as Unread on a read row | accent | no | `mail-read-symbolic`, `mail-unread-symbolic` | Mark as _Read, Mark as _Unread | Als _gelesen markieren, Als _ungelesen markieren |
| end | Delete | destructive | yes | `user-trash-symbolic` | _Delete | _Löschen |

Reasons:

- The two actions are the two paths the widget has. One springs back and changes the row in place,
  one lets the row leave. A demo with two dismissing actions would never show the first.
- The start side is the one that shares its direction with the back swipe (decision 0001, rule 2
  leaves navigation a strip at the leading edge). It carries the action that costs
  nothing when a gesture is read wrong: a read flag flips back with the same swipe. The message
  that disappears sits on the side that is never in dispute.
- Delete is destructive in the HIG's sense and gets the destructive role and an Undo toast. Marking
  as read is neither good nor bad news, so it takes the accent role.
- There is no archive. Adwaita's icon theme has no archive symbol, and archiving is not destructive,
  so it would add a bundled icon and show nothing the two actions do not.

The start action shows the icon and title of what it will do, so an unread row offers Mark as Read.

The row's context menu holds the same actions with one more item, see
[Press and hold a row](#press-and-hold-a-row). Every action a swipe can trigger is in that menu,
and Delete is also on the Delete key.

Delete, its toast and Undo belong to the list, not to a widget. They work from the Delete key with
every widget switched off.

**Undo.** Deleting shows an `AdwToast` with high priority and the default timeout.

| | English | German |
|---|---|---|
| Title, one message | ‘%s’ deleted, with the subject | „%s“ gelöscht |
| Title, several, while the toast still shows | %d message deleted, %d messages deleted | %d Nachricht gelöscht, %d Nachrichten gelöscht |
| Button | _Undo | _Rückgängig |

This is libadwaita's own wording and its own counting pattern (`adw-toast.c:110`, the Toasts demo
page). Undo puts every message the toast counts back at its place. The subject is escaped before
it goes into the title, because a toast title is markup by default.

**Empty.** After the last message: `AdwStatusPage`, icon `mail-read-symbolic`, title "No Messages",
child a `GtkButton.pill` "Restore Messages" that loads the data set again. German "Keine
Nachrichten", "Nachrichten wiederherstellen". The HIG asks for a heading and allows one control on
a placeholder page.

The status page takes the scrolled window's place inside the refresh view, and the bottom bar
stays. A refresh then brings a waiting message and the list is back. `AdwStatusPage` has a scrolled
window of its own, so the refresh view's eligibility rule applies as written. If the view cannot
hold it, that is a gap in `refresh-view.md` to report, not something to solve here.

Measures: tracking error, handoff continuity, decision agreement, frame pacing, touch to present.

### Pull the list down

The list sits in a `PrielRefreshView`.

A refresh takes 1 s and then puts one new, unread message at the top, with "Now" in the time
column (German "Jetzt"). One second is long enough to see the spinner hold and short enough for
twenty repetitions in front of a camera. It is waiting time, so reduced motion and switched-off
animations do not shorten it.

Three messages wait, in this order:

| Sender | Subject | Preview |
|---|---|---|
| Island Ferry | 16:30 crossing cancelled | Strong wind from the north-west. The next ferry leaves at 18:00. |
| Wiebke Tamsen | Re: Mudflat walk on Saturday | One more thing. The creek by the jetty is deeper than it looks, so we cross further south. |
| Harbour Office | Storm warning for tonight | Please check your lines before dark. The office is open until 18:00. |

| Sender | Subject | Preview |
|---|---|---|
| Inselfähre | Fähre um 16:30 fällt aus | Starker Wind aus Nordwest. Die nächste Fähre legt um 18:00 ab. |
| Wiebke Tamsen | Re: Wattwanderung am Samstag | Noch etwas. Der Priel an der Brücke ist tiefer, als er aussieht, wir queren also weiter südlich. |
| Hafenamt | Sturmwarnung für heute Nacht | Bitte prüft vor Einbruch der Dunkelheit eure Leinen. Das Büro ist bis 18:00 besetzt. |

A fourth refresh finds nothing and shows a toast, "No new messages", German "Keine neuen
Nachrichten".

A new row alone is silent to a screen reader. A refresh that adds messages announces "%d new
message", plural "%d new messages", German "%d neue Nachricht", "%d neue Nachrichten", through
`ngettext`, at medium priority on the list. The toast is announced by its overlay.

The same action, `win.refresh`, is on Ctrl+R, on F5 and on the Refresh button of the header bar.

Measures: tracking error under the rubber band, handoff continuity, decision agreement above and
below the threshold.

P19 ended with a go (`docs/decisions/0002-refresh-feasibility.md`) and P21 shipped the widget. The
first version's fallback for a no-go, a banner in place of the gesture and one screenshot less, is
removed.

### Press and hold a row

Each row sits in a `PrielContextBin`. One menu model:

| Section | Item | German | Does |
|---|---|---|---|
| 1 | Mark as _Read, or Mark as _Unread | Als _gelesen markieren, Als _ungelesen markieren | flips the row's weight |
| 1 | _Copy Subject | Betreff _kopieren | copies the subject and shows a toast, "Subject copied", German "Betreff kopiert" |
| 2 | _Delete | _Löschen | deletes the row, with the Undo toast |

The HIG puts a group of one at the bottom of a menu, and Delete is the item to keep apart. Copy
Subject is the third action that has no room on a row with two sides, which is why a context menu
exists beside swipe actions.

Measures: the time from the press to the presented menu, and that movement past the drag threshold
never opens it.

### Open a message

Stock widgets only. Activating a row pushes a page whose title is the sender.

```
AdwToolbarView.view, top bar AdwHeaderBar (the back button is automatic)
└ GtkScrolledWindow, no horizontal scrolling
  └ AdwClamp
    └ GtkBox, vertical, spacing 12, margins 24 top and bottom, 12 start and end
      ├ GtkLabel subject, .title-2, xalign 0, wrap
      ├ GtkBox, horizontal, spacing 12
      │ ├ AdwAvatar, size 32
      │ └ GtkBox, vertical, spacing 3, valign center
      │   ├ GtkLabel sender, .heading, xalign 0
      │   └ GtkLabel time, .caption .dimmed .numeric, xalign 0
      └ GtkLabel preview in full, .body, xalign 0, wrap
```

The margins are the preferences page's (`_preferences.scss:1`). The body is the preview text, not
cut off, so the data set needs no second text per message.

Opening an unread message marks it as read. There is no toast and no Undo, because Mark as Unread
is in the row's menu and on its start side. A list where a message stays bold after it was read looks broken, and
people would take that for a defect of the widgets.

Measures the platform: frame pacing of the push, tracking while the finger drags the page back,
and the reversal in the middle of a swipe.

## Things to Try

The introduction. It is the bottom bar of the root page's `AdwBottomSheet` and the sheet that the
bar opens. It is also the former scene 5: the platform's bottom sheet, now with a job.

### Why a bottom bar

Four forms ran as mocks at 360 px, in both languages, at 100 % and 200 % text.

| Form | *Measured* at 360 px | Verdict |
|---|---|---|
| `AdwBanner` above the list, one sentence and a button | 103 px tall in both languages, 186 px at 200 %. The list keeps 551 of 700 px | Costs a row and a half. A banner is the HIG's pattern for a state that lasts, and an invitation is not a state |
| `AdwToast` at the start | With a "Things to Try" button every title is ellipsized, even the 21 characters of the summary. Every German variant is ellipsized | Cannot be read at the width it is for, leaves after its timeout and cannot be called back |
| Subtitle in the header bar | Fits at 100 % (125 px, German 150 px), ellipsized at 200 % | The slot is the "Recording" marker's. A subtitle is no control: it says something and offers nothing |
| Bottom bar of an `AdwBottomSheet` | 46 px, 48 px at 200 %. The label is 92 px, German 129 px, at 200 % 183 and 257 px. Never ellipsized | Chosen |

An `AdwStatusPage` was ruled out by Pascal before the mocks. It would stand where the list is.

Reasons for the bar:

- It is always there and costs 46 px, less than one row of 75 px. Nothing is saved between starts,
  so a hint that can be dismissed would be back at every start, and one that remembers would need
  a settings schema for a single flag.
- It is one of the things to try. The first version's sheet held a tide table that existed only to
  be dragged. This one is opened because somebody wants to read it, which is how a sheet is used.
- libadwaita makes the bar a button (`adw-bottom-sheet.c:1203`). A tap, a click, Enter and Space
  open the sheet, and so does dragging the bar up. No code of ours.
- It does not take touches from the list, see [Who takes which touch](#who-takes-which-touch).

There is no entry in the primary menu. The bar is on the same page as the menu button and always
visible, so the entry would be a second way to something already on screen. F1 is the keyboard
path.

### Layout

An `AdwBottomSheet` at its defaults (modal, full width, drag handle).

| Part | Content | German |
|---|---|---|
| Bottom bar | `GtkCenterBox.toolbar`, `height-request` 46, a centred label "Things to Try", ellipsize end | Zum Ausprobieren |
| Sheet | `AdwToolbarView`, top bar `AdwHeaderBar` with an `AdwWindowTitle` "Things to Try" as its title widget | Zum Ausprobieren |
| Sheet content | `AdwPreferencesPage` with two `AdwPreferencesGroup`, each row an `AdwActionRow` with title and subtitle, not activatable, no suffix | |

The bar's height is libadwaita's demo's. The title is a title widget because a header bar inside a
bottom sheet with a drag handle hides its default title (`update_title`, `adw-header-bar.c:482`).
`AdwPreferencesPage` is libadwaita's scrolling, clamped page of titled boxed lists. Building the
same from a clamp and list boxes would copy its margins by hand.

| Group | Title | Subtitle |
|---|---|---|
| Priel | | description: Gestures for a touchscreen. With a pointer or the keyboard, the row’s menu and the Refresh button do the same. |
| | Swipe a Row | Marks it as read one way and deletes it the other |
| | Pull the List Down | Checks for new messages |
| | Press and Hold a Row | Opens its menu |
| Platform | | description: Unchanged GNOME widgets, for comparison. |
| | Open a Message | Tap a row, then swipe the page back |
| | Drag This Sheet | Pull it down or flick it away |

| Group | Title | Subtitle |
|---|---|---|
| Priel | | Beschreibung: Gesten für den Touchscreen. Mit Zeiger oder Tastatur geht dasselbe über das Menü der Zeile und den Knopf „Aktualisieren“. |
| | Eine Zeile wischen | In die eine Richtung als gelesen markieren, in die andere löschen |
| | Die Liste nach unten ziehen | Sieht nach neuen Nachrichten |
| | Eine Zeile gedrückt halten | Öffnet ihr Menü |
| Plattform | | Beschreibung: Unveränderte GNOME-Widgets, zum Vergleich. |
| | Eine Nachricht öffnen | Eine Zeile antippen, dann die Seite zurückwischen |
| | Dieses Blatt ziehen | Nach unten ziehen oder wegschnippen |

- "One way" and "the other" name no side, so the text is right in a right-to-left layout too.
- The group description is the accessibility sentence: every gesture has a pointer and a keyboard
  path, and the sheet says where.
- A row is visible only while its widget is on in Preferences, and the Priel group only while it
  has a row. The sheet never asks for a gesture that does nothing. With all three off it is the
  two platform rows, a short sheet as the first version had.
- "Platform" and "Plattform" are the first version's sidebar section title, kept.

*Measured:* the sheet is 546 px tall at compact, German 559 px, and 526 px at medium and wide. The
list stays visible above it at every size. At 200 % text the sheet takes the window's height less
30 px and its page scrolls (natural height 1069 px, German 1198 px). No label is ellipsized at any
size.

Measures the platform: frame pacing while the sheet follows the finger, and the handoff when it is
flicked closed.

## Preferences

An `AdwPreferencesDialog` from the primary menu, title "Preferences", German "Einstellungen". One
page, two groups, six `AdwSwitchRow`. Only settings that change what the list does.

| Group | Row | German | Subtitle | German | Default |
|---|---|---|---|---|---|
| Priel | Swipe Actions | Wischaktionen | | | on |
| | Pull to Refresh | Zum Aktualisieren ziehen | | | on |
| | Context Menu | Kontextmenü | Also the pointer and keyboard path to the swipe actions | Auch der Weg zu den Wischaktionen mit Zeiger und Tastatur | on |
| Conditions | Long List | Lange Liste | 1,000 messages instead of twelve | 1.000 Nachrichten statt zwölf | on |
| | Drag with Mouse | Mit der Maus ziehen | Swipe rows, pull to refresh and drag the list with the mouse. Scrolling coasts in a simplified way; a touchscreen shows the real feel | Zeilen wischen, zum Aktualisieren ziehen und die Liste mit der Maus ziehen. Der Nachlauf ist vereinfacht, das echte Gefühl zeigt ein Touchscreen | off |
| | Reduced Motion | Reduzierte Bewegung | Follows the system until changed here | Folgt dem System, bis es hier geändert wird | the system's |

The Priel group has a description: "Switched off, a widget is taken out of the list. With all
three off, the list is GNOME’s widgets alone." German: "Abgeschaltet wird ein Widget aus der Liste
genommen. Ohne alle drei besteht die Liste nur aus GNOME-Widgets." The second group is
"Bedingungen" in German.

| Decision | Reason |
|---|---|
| Off means the widget is not built, not that it is disabled | A disabled bin still has its controllers in the path of every touch. Only a tree without the widget is a baseline that measures the platform. `PrielSwipeAction:enabled` and `PrielRefreshView:enabled` are not used for this |
| A switch applies at once. The list keeps its messages and its scroll position | The dialog covers the list, and the result is there when it closes |
| With Pull to Refresh off the Refresh button and Ctrl+R go too | See [Header bars](#header-bars) |
| With Context Menu off and Swipe Actions on, marking as read has no pointer or keyboard path | A condition for a comparison, not a state the demo ships in. The subtitle says it |
| Drag with Mouse sets `allow-mouse-drag` on every `PrielSwipeBin` and on the `PrielRefreshView`, and applies at once | Mirrors `AdwSwipeTracker:allow-mouse-drag`, off by default. The switch is a condition of the comparison, so it sits with Long List. With Swipe Actions and Pull to Refresh both off it changes nothing. `PrielContextBin` has no such property: the right button already opens its menu |
| Scroll View puts the list in a `PrielScrollView` (on in the Home preset, and with `--scroll-view` in any preset); off is stock `GtkScrolledWindow` | The comparison P31 and P33 measure. The nesting is the refresh view around the scroll view around the list, and with Pull to Refresh off the scroll view sits in the body directly. The bench runs `--scene=1 --scroll-view` ([scroll-view.md](scroll-view.md), "The device criterion") |
| Drag with Mouse also lets the mouse drag-scroll the list (through the scroll view's `allow-mouse-drag`) | Pascal, 2026-11-26. Without it a mouse press and vertical drag on a row opens the row: `GtkGestureClick` emits `released` after the pointer passed the drag threshold, and `GtkListView` activates on it (single click activate), where `GtkListBox` guards with `stopped`. A finger never meets this, because `GtkScrolledWindow`'s touch-only drag claims the sequence and cancels the click. The mouse gets the same claim, so the mouse behaves like a finger in the demo. See [Drag with Mouse](#drag-with-mouse) |
| Reduced Motion sets `GtkSettings:gtk-interface-reduced-motion` for the process, as `--reduced-motion` does | The three widgets and libadwaita read the same property ([adwaita-vocabulary.md](adwaita-vocabulary.md)). Nobody has to leave the demo and find the system setting during a review |
| Nothing is saved | A screenshot or a measurement must not depend on who used the demo last. The demo has no settings schema and gets none |
| Order: the three widgets in the order of the app's summary, then the conditions | Swipe, pull and press |

### Drag with Mouse

With the switch on, the list's `PrielScrollView` gets `allow-mouse-drag` ([scroll-view.md](scroll-view.md)):
a press and vertical drag scrolls the list with the same claim, rubber band and fling as a finger.
`demo/demo-mouse-scroll.c`, which did this for the stock `GtkScrolledWindow` with GTK's friction
model and no overshoot, is gone. With the Scroll View switch off the list is stock GTK again, and a
mouse press and vertical drag opens the row, which is what the comparison shows.

*Measured:* at compact the page's natural height is 496 px in both languages and the dialog shows
it without scrolling. At medium and wide the dialog floats at 640 × 509 px. At 200 % text and
compact the page is 859 px tall, German 968 px, and scrolls. No label is ellipsized.

### What is not a setting

The brief asked for the provisional decisions as switchable alternatives where that is cheap. It is
not cheap for either, and each has a stand-in.

| Alternative | Why there is no switch | Stand-in |
|---|---|---|
| A shorter wait before the Undo toast (swipe-bin decision 11) | The wait is the widget's exit and collapse. No property sets it, and the demo links the public library only: `libpriel_internal` exists for tests. A timing property added for a review would be public API to keep or to break | Reduced Motion. Under it the collapse jumps and the exit stays (decision 14), which is the alternative the note on decision 11 names: "the collapse is what to shorten, and the exit stays" |
| The menu at the row's corner for a finger (context-bin decision 3) | `priel_context_bin_popup ()` opens at the corner, but only when called. To use it for a finger the demo would have to recognise the long press itself, which is the widget's job | The Menu key and Shift+F10 open the same menu at the bottom start corner of the same row |
| Animations off | For tests. `--no-animations` stays | |
| One switch per side of the swipe | Two more rows for a comparison nobody makes | |
| Dark, high contrast, text size, right to left | The system's, the Inspector's and Adaptive Preview's | |

## Messages and its sidebar

Messages, the conversations app of the suite, is the host of the sidebar gesture
([sidebar-gesture.md](sidebar-gesture.md), "Host app"): the one app whose rows carry a start and an
end action, so the edge swipe, the row swipe and the back swipe meet in one tree. The page holds an
`AdwBreakpointBin` with an `AdwOverlaySplitView`; the sidebar lists the folders Inbox, Unread and
Archived on a `navigation-sidebar` list, and choosing one filters the conversations and closes the
sidebar while it is collapsed. Archiving a conversation moves it to Archived until the app ends.
The split view is collapsed below 600sp and docked above. A toggle button with the icon
`sidebar-show-symbolic`, named "Toggle Sidebar" (German "Seitenleiste umschalten"), and F9 are
the path without a touchscreen; the gesture properties stay at their defaults. The leading 32 px of
the page open the sidebar, and the back swipe starts beyond them.

## Presets and states

`--scene=<n>` and `--state=<name>` stay, with the same numbers and names. `dev/screenshot.sh`, the
bench replay, the phase files P11 to P21 and `dev/device.md` call them, and every one of those
calls keeps working unchanged.

A scene is now a preset: five of the six switches of Preferences, set before the window shows. Drag with Mouse is off in every preset.
Reduced Motion has its own switch, `--reduced-motion`. Anything a preset does, a person can do in
Preferences, and the dialog shows a preset's switches as they are.

| `--scene` | Name in `dev/screenshot.sh` | Swipe Actions | Pull to Refresh | Context Menu | Long List | Is |
|---|---|---|---|---|---|---|
| 0, the default | `home` | on | on | on | on | the app as it starts, every feature on |
| 1 | `long-list` | off | off | off | on | stock: the former scene 1 |
| 2 | `swipe-actions` | on | off | on | off | the former scene 2, which had the menu too |
| 3 | `pull-to-refresh` | off | on | off | off | the former scene 3 |
| 4 | `back-swipe` | off | off | off | off | stock: the former scene 4 |
| 5 | `bottom-sheet` | off | off | off | off | stock: the former scene 5 |
| 6 | `context-menu` | off | off | on | off | the former scene 6 |

- Presets 2, 3 and 6 hold one widget each, as the scenes did. The numbers in `docs/results/` stay
  comparable, and a difference between a preset and 0 is what the other widgets cost.
- Presets 1, 4 and 5 hold no Priel widget. They are the stock-only platform measurement. 4 and 5
  set the same switches and differ in nothing but the number, which the phase files and the
  result log use.
- The stock presets now have a navigation view and a bottom sheet above the list, both stock. The
  platform numbers taken before came from a tree without them, so P22 takes the baseline of
  preset 1 once more and logs it beside the old one.
- `home` moves from scene 2 at `rest` to preset 0 at `rest`. P11's gate takes its German shot
  through `home` and keeps working.
- The switch keeps its name. A new name would touch five phase files, a script and the result log
  and change nothing a person sees. Its help text becomes "Start with preset <n> (0 to 6)", German
  "Mit Voreinstellung <n> starten (0 bis 6)", and the one for `--state` "Show state <name>",
  German "Zustand <name> zeigen".

States are no longer per scene. A state works in every preset that has what it needs. Asked for in
a preset that does not, the demo ends as it does today, with `priel-demo: unknown scene or state`
and a failing exit status.

| State | Needs | Shows |
|---|---|---|
| `rest` | | the list. The default |
| `scrolled` | Long List | row 500 at the top of the view |
| `end-below` | Swipe Actions | row 4 held 48 px towards the start, below any threshold |
| `end-armed` | Swipe Actions | row 4 held at half its width towards the start, armed, Delete under it |
| `start-armed` | Swipe Actions | row 2 held at half its width towards the end, armed, Mark as Read under it |
| `deleted` | | row 4 gone, the toast showing |
| `empty` | | the status page |
| `pulling` | Pull to Refresh | the list held 48 px down, not armed |
| `armed` | Pull to Refresh | a pull of 200 px, past the arm distance of 144 px, armed |
| `refreshing` | Pull to Refresh | the holding gap with the spinner, held for as long as the window is open |
| `refreshed` | Pull to Refresh | the first waiting message at the top |
| `pushed` | | row 4's message page |
| `open` | | Things to Try, open |
| `menu-open` | Context Menu | row 4's menu, opened as by a long press at the middle of the row |
| `preferences` | | the Preferences dialog. New |

`swiping-back` was dropped (2026-11-26): the stock navigation view has no way to hold a swipe, and the demo shows only states the widgets really reach.

States reach widget internals through the library's private seam; the demo links the internal static library for that reason, and the installed library gains no symbol.

A state that names a row means the row of the data set with that number, counted from 1. Half the
width is past the threshold of max(72 px, 35 %) at every size the demo has.

`sidebar` is gone with the sidebar. No script and no phase file used it.

`dev/screenshot.sh` keeps every name it has, takes `scene-0` to `scene-6`, and `all` writes
`home.png` besides the six it wrote before.

## Probe and debug affordances

- The probe has one switch: "Record Measurements" in the primary menu. `--probe=<csv>` turns it on
  from the command line. There is no button for it in any header bar.
- While it records, the `AdwWindowTitle` of both pages shows the subtitle "Recording", German
  "Aufzeichnung läuft". A frame from a camera run can be told from a normal one, and a screenshot
  taken by mistake during a run is caught on sight. *Measured:* at 360 px and 200 % text the German
  subtitle is ellipsized. It is a marker for a camera and stays.
- The probe reads the scroll position, the release velocity and the claim jump from the list. Its
  columns and their meaning do not change.
- Started from the menu, a recording goes to `recordings/probe-<YYYYMMDD-HHMMSS>.csv` under the
  user data directory. Switching it off shows a toast, "Recording saved" with the button "Show in
  _Files", German "Aufzeichnung gespeichert" and "In _Dateien anzeigen". The button calls
  `gtk_file_launcher_open_containing_folder`.
- Inspector and Adaptive Preview are the other two debug items, in the same menu section.
- No screenshot shows any of this. No state opens the primary menu, `dev/screenshot.sh` never
  passes `--probe`, and the subtitle is empty in every shot.

## Screenshots

Five screenshots, six files. Each comes from `dev/screenshot.sh` under `dev/headless-run --scale 2
--window-shot` on a monitor of 2560 × 1720, with default settings, the window with its shadow and
rounded corners on a transparent ground. All of them are preset 0, the app as it starts.

| File in `docs/screenshots/` | State | Size | Scheme | Language |
|---|---|---|---|---|
| `1-swipe-actions.png` | `end-armed` | wide | light | English |
| `1-swipe-actions.de.png` | `end-armed` | wide | light | German, an `xml:lang="de"` image of the first screenshot |
| `2-undo.png` | `deleted` | compact | light | English |
| `3-pull-to-refresh.png` | `refreshing` | compact | light | English |
| `4-context-menu.png` | `menu-open` | compact | dark | English |
| `5-preferences.png` | `preferences` | medium | light | English |

| # | Caption | German |
|---|---|---|
| 1 | Swipe a row to delete it or mark it as read | Eine Zeile wischen, um sie zu löschen oder als gelesen zu markieren |
| 2 | Every deletion can be undone | Jedes Löschen lässt sich rückgängig machen |
| 3 | Pull the list down to check for new messages | Die Liste nach unten ziehen, um nach neuen Nachrichten zu sehen |
| 4 | Press and hold a row to open its menu | Eine Zeile gedrückt halten, um ihr Menü zu öffnen |
| 5 | Switch a widget off to compare with unchanged GNOME widgets | Ein Widget abschalten, um mit unveränderten GNOME-Widgets zu vergleichen |

The first shot is the default window with a row in mid-swipe, which is the library in one picture.
Three shots are compact because a phone is what Priel is for. One is dark to show that dark works,
and it is not the first. The fifth replaces the bottom sheet of the first version: the dialog says
in one picture what the old caption said about three scenes. Things to Try needs no shot of its
own, since its bar is at the bottom of the other four.

## App identity

| Field | Value | Reason |
|---|---|---|
| ID | `eu.jumplink.PrielDemo` | AGENTS.md |
| Name | Priel Demo (10 characters), the same in German | libadwaita's is "Adwaita Demo" |
| Summary | Swipe, pull and press (21) | three verbs for the three widgets, no article, no technical word |
| Summary, German | Wischen, ziehen, drücken (24) | |
| Developer | id `eu.jumplink`, the name Curlew's metainfo uses | one publisher for both apps |
| Licences | metadata CC0-1.0, project `LGPL-2.1-or-later AND MIT` | the Flatpak ships the library and the demo |
| Categories, keywords | `GTK;Development;` and `Priel;Adwaita;gesture;swipe;touch;` | libadwaita's demo. The technical words go here, as Flathub asks |
| Form factor | `display_length` at least 360, recommends pointing, keyboard and touch | libadwaita's demo |
| Brand colours | light `#99c1f1` (Blue 1), dark `#1a5fb4` (Blue 5) | the creek's blues behind a sand-coloured icon, checked again when the icon exists |

Description:

> Priel Demo shows the widgets of the Priel library in one list of messages. Rows act when you
> swipe them, the list checks for news when you pull it down, and a menu opens when you press and
> hold. Each of them works with a finger, a pointer and the keyboard.
>
> Each widget can be switched off, which leaves unchanged GNOME widgets, so both can be compared
> on the same device. The demo can also record how long every frame took, which is how the project
> measures itself.

> Priel Demo zeigt die Widgets der Priel-Bibliothek in einer Liste von Nachrichten. Zeilen
> reagieren, wenn man sie wischt, die Liste sieht nach Neuem, wenn man sie nach unten zieht, und
> ein Menü öffnet sich, wenn man gedrückt hält. Alles funktioniert mit Finger, Zeiger und Tastatur.
>
> Jedes Widget lässt sich abschalten. Dann bleiben unveränderte GNOME-Widgets, und beides lässt
> sich auf demselben Gerät vergleichen. Die Demo kann außerdem aufzeichnen, wie lange jedes Bild
> gebraucht hat. So misst sich das Projekt selbst.

## Icon concept

The demo's icon is also Priel's identity and the logo in the README, the way the Adwaita Demo icon
stands for libadwaita. It is drawn in-house as SVG with Fable and reviewed by Pascal, as Curlew's
icon was. It is not commissioned. This phase draws nothing; a later step does.

A Priel is a tidal creek, a channel the ebbing water cuts into the mudflat of the Wadden Sea. The
sibling app Curlew is named after the wading bird that feeds along it.

The rules every idea is held to, from the HIG's
[App Icons](https://developer.gnome.org/hig/guidelines/app-icons.html) page:

| Rule | What it means here |
|---|---|
| Metaphor: simple, recognisable, with a clear relationship to the app's name. No mascot, no logo that needs a visual style | the creek, not the bird |
| Size and shape: drawn in 128 × 128 without filling it, on the template's guides, bottom on the baseline, no extreme aspect ratio | template guides *measured* in `template-hig.svg`: square 103 × 103 at (12.5, 12.5) with radius 8, wide rectangle 111 × 87, tall rectangle 87 × 111, circle of radius 59.5 around the centre. The square and the wide rectangle end at y = 115.5, which is the baseline for a slab. The circle reaches down to 123.5 |
| Perspective: not flat. Top and front of the object together, the front profile darker, usually no taller than 4 px | one slab or disc seen from above and slightly in front |
| Material and lighting: the standard palette as the base, flat colour on straight surfaces, gradients only on curved ones, no shadow outside the silhouette | palette names and hex values below |
| Detail: seen at 64 px, scaled down to 32 px, on the 2 px grid | nothing thinner than 4 px carries meaning |
| Symbolic: the same metaphor, 16 × 16, no perspective, 2 px strokes, one colour, and it must survive inverted colours (UI Icons page) | each idea names its symbolic |

Flathub adds: no baked-in shadow or glow, good contrast on light and dark grounds, no dark colour
at the edges, and more than a flat one-colour symbol.

### Idea A: the creek in the flat (recommended)

- **Metaphor.** A piece of mudflat with one creek winding through it. The creek is the path water
  takes across the flat, and a gesture is the path a finger takes across the screen. The S of the
  channel is a swipe that changes direction, which is the reversal the library is built to follow.
- **Composition.** The square guide. A rounded slab seen from above and slightly in front: top
  face 104 × 100 with radius 8, under it a front profile 4 px tall that ends on the baseline. One
  channel crosses the top from the far edge, right of the middle, to the near edge, left of the
  middle, in a single S. It is 10 px wide at the far edge and 22 px at the near edge, as a creek
  widens towards the sea and as perspective asks. Where it reaches the near edge it cuts a notch
  into the front profile, so the slab has depth and the water has a bed. Two short ripple marks in
  the sand follow the outer bank of each bend.
- **Palette.** Sand top Brown 1 `#cdab8f`, ripple marks Brown 2 `#b5835a`, front profile Brown 3
  `#986a44`. Water Blue 3 `#3584e4`, a 2 px highlight along one bank Blue 1 `#99c1f1`, the notch in
  the profile Blue 5 `#1a5fb4`. Flat colours throughout, since every surface is straight.
- **At 128 px** slab, creek, highlight, ripple marks, notch. **At 32 px** a sand-coloured tile with
  a blue S, and the ripple marks are gone without loss. **Symbolic, 16 px:** a filled rounded
  square of 14 × 14 with the S left out as a 2 px gap. It reads the same inverted, because the
  shape is the gap.
- **Why it is the recommendation.** It is the name, drawn, which is the HIG's first wish for a
  metaphor. The silhouette is a calm square and the S inside it is the one thing to remember. It
  stands for all three widgets, because it shows motion and no control. Next to Curlew it makes a
  pair: the same sand and the same blues, the bird and the place it feeds.

### Idea B: the row at ebb

- **Metaphor.** The HIG allows a simplified version of a distinctive UI. Three list rows, the
  middle one slid aside, and under it water shows, the way the ebb uncovers the creek bed.
- **Composition.** The wide rectangle guide. A card of three rows, top face 112 × 84 with a 4 px
  front profile. The middle row is shifted 28 px to the right and overhangs the card's edge by
  8 px. The strip it uncovers is water with a small wave line.
- **Palette.** Rows Light 2 `#f6f5f4`, separators Light 3 `#deddda`, front profile Light 4
  `#c0bfbc`. Water Blue 3 `#3584e4`, wave line Blue 1 `#99c1f1`.
- **At 128 px** card, separators, the shifted row, the water with its wave line. **At 32 px** three
  pale bars, the middle one out of line, with a blue block. **Symbolic, 16 px:** three 2 px bars,
  the middle one shifted by 3 px.
- **Against it.** It shows one widget of three. A pale card of bars looks like many list and notes
  apps, and pale edges are weak on a light ground. The link to the name has to be explained.

### Idea C: the touch in the tide pool

- **Metaphor.** A round pool left on the flat at low water, and in it the rings of a single touch.
- **Composition.** The circle guide. A sand disc with a 4 px front profile, in it a pool, off
  centre a point with two rings that widen away from it.
- **Palette.** Sand Brown 1 `#cdab8f`, profile Brown 3 `#986a44`. Pool Blue 3 `#3584e4`, rings Blue
  1 `#99c1f1`, the point Light 1 `#ffffff`.
- **At 128 px** disc, pool, point and both rings. **At 32 px** a blue disc with one ring in a sand
  rim. **Symbolic, 16 px:** a dot with two arcs.
- **Against it.** Rings around a point already mean wireless, sonar, a location and a recording in
  other icons, so it is not unique, which the HIG asks for. A pool is not a creek, so the name is
  only near. At 32 px it comes close to the one-colour symbol Flathub calls too simple.

A nightly variant is not part of v0. When a development build gets its own ID, App Icon Preview
generates the variant from the same SVG.

Drawn: 2026-11-25, idea A, in-house with Fable. Review by Pascal is open.

- `demo/icons/hicolor/scalable/apps/eu.jumplink.PrielDemo.svg`, the app icon
- `demo/icons/hicolor/symbolic/apps/eu.jumplink.PrielDemo-symbolic.svg`, the symbolic
- `demo/meson.build` installs both into the hicolor theme. Both files are CC0-1.0, like the demo's
  other assets.

The drawing departs from the text of idea A in four places, each a judgement made on the rendered
previews at 16, 32, 64 and 128 px:

| Idea A says | Drawn | Why |
|---|---|---|
| ripple marks follow the outer bank of each bend | two straight marks in the lee of each bend, parallel to the near edge | arcs around the bends read as vibration lines or as brackets around a letter. Short level strokes are how a map marks a tidal flat, and they fill the two open corners of the tile |
| a 2 px Blue 1 highlight along one bank | the highlight lies along the bank nearer to the viewer, whichever side that is | it follows from the construction below and keeps one light direction |
| no bank wall | a Brown 3 wall, 2 px, along the bank farther from the viewer | the creek is cut into the flat. Without the wall the S lay on the tile like a printed letter |
| 10 px wide at the far edge | 9 px, and 22 px at the near edge | measured along the edges, which the creek crosses at an angle |

The wall and the highlight are one construction. The file holds the creek's outline twice, the
second time 2 px farther from the viewer, which is how the HIG's perspective shows a recess. The
symbolic is as specified, with a tile radius of 2 px.

## Follow-ups for other phases

From P10, all three done in P11:

- P11 needs the data set and the row from its first commit. The plan listed `demo/data/` under P22.
- P11's switch list gains `--size=<width>x<height>`.
- A compact shot with a shadow needs a monitor larger than the window. P11's gate takes its German
  shot on a 360 × 740 monitor, where the window fills the width.

From the revision of 2026-11-26:

- `p22-gallery.md` is updated with this file. Its old last gate line grepped
  `demo/scenes/scene-1*`, files that never existed, since the scenes were one generic class. It
  passed without checking anything. The new gate checks the widget tree.
- `p23-gallery-review.md` asks how the refresh gap looks "in a sidebar" (lines 25 to 26). The demo
  has no sidebar, and the first version's sidebar never held a refresh view. The question needs
  another place to look, or goes, before P23 runs.
- P24, P25 and P29 speak of "the six scenes", and the plan's index calls P22 "Six scenes,
  screenshots". For a measurement the six scenes are presets 1 to 6. The wording is updated when
  those phases are prepared, and the index with them.
- `demo/scenes/` goes. These strings leave `po/`: the tide table's ("High water at 11:52", "Tides
  Today", "Low Water", "High Water"), the scene titles "Back Swipe" and "Bottom Sheet", the
  shortcuts section "Scenes" and "Toggle Sidebar". The other four scene titles are rows in
  Preferences now.
- `p10-demo-spec.md` is done. Its gate counts six `## Scene ` headings in this file, and the count
  is 0 now. That line records a gate that passed on 2026-11-25, and no script runs it again. It
  stays as written, and Pascal decides whether a closed phase's gate is rewritten.
- *Measured* while mocking: the Undo toast, "‘Your bike is ready’ deleted" with its button, is
  ellipsized at 360 px. It is libadwaita's wording and libadwaita's toast, and it was so in the
  first version. Left as it is, and named here so the device review does not find it as news.
- The detail page shows no swipe row. Rule 2 shows on Contacts and Messages, which the home page
  pushes: their rows open the start side everywhere but in the leading 32 px.

## Decisions for sign-off

Pascal approves or changes these, then adds a line of the form `Signed off: <date>` at the end of
this file.

Items 1 to 11 are the first version, signed off on 2026-11-25. Where the revision changes one, it
says so in brackets.

1. The shell is an overlay split view as in Files, not the navigation split view of libadwaita's
   demo, with the edge gesture off, so scene 2 keeps both actions on the phone under each rule.
   [Replaced by 12. The aim holds: both sides work on the phone under each rule.]
2. Sizes: wide 1000 × 700, medium 800 × 600, compact 360 × 700, minimum 360 × 294, one breakpoint
   at 580sp. [The sizes hold. The breakpoint goes, see 13.]
3. The sidebar has no icons and two groups, Priel's scenes first and "Platform" second. [Replaced
   by 12. The two groups live on in Things to Try.]
4. One three-line message row for all six scenes, with `.rich-list`'s padding moved onto the
   content by two rules of demo CSS. [Holds, for the one list.]
5. The data set: an island in the Wadden Sea, these senders and texts, a clock fixed at 19 Nov
   2026, 24-hour times in both languages.
6. Scene 2: read and unread at the start in the accent role, Delete at the end in the destructive
   role, no archive, libadwaita's Undo wording. [Holds, for the list.]
7. Scene 3: a refresh takes 1 s and adds one unread message marked "Now". A header-bar button and
   Ctrl+R do the same. [Holds, for the list.]
8. The probe switch is in the primary menu, and a "Recording" subtitle shows while it runs.
9. The five screenshots, their sizes and their captions, with the German image for the first.
   [The first four hold. The fifth is replaced, see 21.]
10. Name "Priel Demo", summary "Swipe, pull and press", the two brand colours, and the German
    scene titles "Aktualisieren" and "Unteres Blatt". [Name, summary and colours hold. The scene
    titles go, see 22.]
11. Icon idea A, the creek in the flat, drawn in-house with Fable.

Items 12 to 23 are the revision of 2026-11-26. They were first delegated to the revision, and
Pascal signed them off as proposed on the same day. Item 24 is his addition of that day.

12. One list with all three widgets on every row, on the root page of a navigation view. Tapping a
    row pushes its message. No sidebar, no scenes.
13. No breakpoint. The list is clamped to 600sp, and the default window stays 1000 × 700.
14. A row opens on one tap (`single-click-activate`), and opening an unread message marks it as
    read.
15. The introduction is a bottom bar, "Things to Try", always visible, 46 px tall. It opens a sheet
    that lists five things to do. No banner, no toast, no status page, no entry in the primary
    menu. F1 opens it.
16. That sheet is the former bottom sheet scene. The tide table is gone.
17. Preferences: five switches in two groups, Swipe Actions, Pull to Refresh, Context Menu, Long
    List and Reduced Motion. Off means the widget is not built. Nothing is saved.
18. No switch for the Undo delay and none for the menu at the row's corner. Reduced Motion and the
    Menu key stand in for them.
19. `--scene` 0 to 6 are presets of those switches, 0 the default and 1 to 6 the former scenes.
    States work in every preset that has what they need. `sidebar` goes and `preferences` is new.
20. The Refresh button is at the start of the header bar and goes away with Pull to Refresh.
    Delete and Undo work with every widget off.
21. The fifth screenshot is the Preferences dialog at medium size, with its caption. All five are
    preset 0.
22. The description's new wording in both languages. "Pull to Refresh" is "Zum Aktualisieren
    ziehen" in German now that no sidebar limits it, and "Unteres Blatt" is no longer a string.
23. The fallback for a no-go in P19 is removed, since P19 ended with a go.
24. Mouse drag is a switch, not a non-setting: "Drag with Mouse", German "Mit der Maus ziehen",
    off by default and off in every preset. It sets `allow-mouse-drag` on the swipe bins and the
    refresh view. The widget API is in swipe-bin decision 15 and refresh-view's gesture table.
    [Revises 17 and 18: six switches, and mouse drag leaves the table of what is not a setting.]

Signed off: 2026-11-25 (Pascal, all eleven points as proposed; relayed in chat)

Signed off: 2026-11-26 (Pascal, items 12 to 23 as proposed, and item 24 as his own decision; relayed in chat)
