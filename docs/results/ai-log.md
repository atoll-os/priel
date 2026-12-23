# AI experiment log

One row per plan phase: who wrote it, how many review rounds it took, and the defects a person
found that the gates missed. A defect the gates caught does not belong here.

| Phase | Written by | Review rounds | Defects a person found that the gates missed |
|---|---|---|---|
| P00 | `paid-sonnet` | 0 | none yet |
| P10 | `paid-opus` with Fable | 0, two additions from Pascal before the first draft (icon drawn in-house, three ideas held to the HIG) | none yet |
| P09 | `paid-sonnet` | 0 | none yet |
| P01 | `paid-sonnet` | 0 | none yet |
| P03 | `paid-sonnet` | 0 | none yet |
| P06 | `paid-sonnet` | 0 | none yet |
| P02 | `paid-sonnet` | 0 | none yet |
| P11 | `paid-sonnet` | 0 | none yet |
| P04 | `paid-sonnet` | 0 | none yet |
| P07 | `paid-sonnet` | 0 | none yet |
| P19 | `paid-sonnet` | 0 | none yet |
| P05 | `paid-sonnet` | 0, three corrections from Pascal (pairing, tolerance, reversal) | the gate measured a 2 % tolerance Adw itself misses; a velocity-window difference only showed under ASan |
| P20 | `paid-opus` with Fable | 1, decision 8 changed by Pascal at sign-off (an app-set refresh on a scrolled list floats instead of opening the gap). The revision found that no `@media` rule of a reference had ever matched in `tests/render` | none yet |
| P12 | `paid-sonnet` | 0 | none yet |
| P13 | `paid-opus` with Fable | 0 | none yet |
| P17 | `paid-opus` with Fable | 0 | none yet |
| P21 | `paid-sonnet` | 0, one review note from Pascal during the phase (vertical pull traces broke the horizontal corpus and replay) | none yet |
| P18 | `paid-sonnet` | 0 | none yet |
| P14 | `paid-sonnet` | 0 | none yet |
| P22 | `paid-sonnet` | 0, five review notes from Pascal during the phase (icons missing uninstalled, store built from the wrong switch so presets 0 and 1 showed 12 rows, mouse drag cannot scroll the list, start with every feature on, swiping-back has no seam) | none yet |
| P32 | `paid-opus` with Fable | 0 | none yet |
| P33 | `paid-sonnet` | 0 | none yet |
| P50 | `paid-opus` with Fable | 0 | none yet |
| P51 | `paid-opus` with Fable | 0 | none yet |
| P61 | `paid-sonnet` | 0 | none yet |
| P62 | `paid-sonnet` | 0 | none yet |
| P63 | `paid-sonnet` | 0 | none yet |
| P53 | `paid-opus` with Fable | 0 | none yet |
| P52 | `paid-sonnet` | 0 | none yet |
| P55 | `paid-opus` with Fable | 0 | none yet |
| P54 | `paid-sonnet` | 0 | none yet |
| P67 | `paid-sonnet` | 0 | none yet |
| P68 | `paid-opus` draft, signed by delegation (0008), no Fable revision | 0 | none yet |
| P56 | `paid-sonnet` | 0 | none yet |
| P69 | `paid-sonnet` | 0 | none yet |
| P70 | `paid-sonnet` | 0 | none yet |
| P71 | `paid-sonnet` | 0 | none yet |
| P72 | `paid-opus` (measurement on the 6T) | 0 | none yet |
| P73 | three `paid-sonnet` agents (shell and Messages, Photos, Clock and Settings), brief by the orchestrating session (0008) | 0 | none yet |
| P74 | `paid-opus` (follow-up of P72, in its plan file) | 0 | none yet |
| P75 | not run: the libspongy port was stopped on 2026-11-30 before any code, because all three demos felt good on the device | 0 | none |
| P76 | writer not recorded in the repo; decision 0001 changed to rule 2 by Pascal on 2026-11-30 after his 6T verdict | 0, one verdict from Pascal (the P73 shell pushes every app, so rule 1 dragged the page back on a row swipe) | rule 1 dragged the whole page back instead of opening a contact row's start action; only the device showed it |
| P77 | writer not recorded in the repo; the soft-edge and flywheel comparison of 2026-11-30 (`42d4b31`, `2cfc43f`, `d976ac5`), removed again by P78 (`2e21a8e`), which kept only `ebb_edge_damp` | 0 | none yet |
| P78 | writer not recorded in the repo; libspongy's behaviour adopted by Pascal on 2026-11-30 | 0 | none yet |
| P79 | writer not recorded in the repo (plan row only in the commit log and tests/meson.build) | 0 | on the 6T (2026-12-05) a row still lit when a finger rested ~130 ms before scrolling, longer than the 100 ms press delay; fixed in #5 (150 ms). Open: the list sometimes jumps a little while scrolling (6T, 2026-12-06) |
| P80 | writer not recorded in the repo (the keyboard resize, see tests/meson.build) | 0 | none in Priel. On the 6T the window gets rounded corners while the keyboard is up: VibeOS's keyboard fit unmaximizes it (gnome-shell patch 0003), logged for VibeOS |
| P81 | writer not recorded in the repo (focus after a touch page change, see tests/meson.build) | 0 | none (6T, 2026-12-05) |
| P82 | `paid-sonnet` (feel work, no spec) | 0 | none (6T, 2026-12-05) |
| P83 | `paid-sonnet` (feel work, no spec) | 0 | none (6T, 2026-12-05) |
| P84 | `paid-sonnet` (feel work, no spec) | 0 | none (6T, 2026-12-05) |
| P85 | `paid-sonnet` (feel work, no spec) | 0 | none (6T, 2026-12-05) |
| P86 | `paid-sonnet` (cleanup: the self-test's CRITICALs in `PrielSwipeBin`, rule 2 in the design docs and tests, `po/priel.pot`, release builds ignore `PRIEL_DEVICE_SCALE`); row added 2026-12-09 | 0 | none yet |
| P59 | `paid-opus` with Fable; signed by the orchestrating session (0008) | 0 | none yet. The stock `AdwOverlaySplitView` gesture (since 1.4, measured) is the block; no Priel type, P60 shrinks to the row's second strip, the Messages host and tests |
| P98 | `go` (GLM-5.3, verified by the orchestrating session) | 0 | the open "list jumps" of P79: none of the four candidate traces caught it, reproduced only from Pascal's recording of 2026-12-10 -- a list view re-anchors mid-flight on a row whose height it had only estimated, and the write lands inside the frame; the in-frame branch ignored it and the next fling tick wrote the stale origin's curve over it (+522 px in one frame on the 6T). Failing-first test `test_m3_fling_follows_a_midflight_reanchor`; a flinging axis now rebases `origin` and `want` on the child's write. Pascal's feel on the 6T remains (G1) |
| P57 | `paid-opus` draft, Fable revision; signed by the orchestrating session (0008). Review: the Fable claims checked against the installed GTK headers (`gtklistitemfactory.h:42`, `gtklistitem.h:32`) and the band numbers against `end-of-content.md`'s curve; the `dragging-away` reference viewed at 360 × 740 | 0 | none yet. Fable kept 144 px but as its own `dismiss_arm_px`, put the missing 0.55 into the zoom band, cut the fade to 288 px, kept the zoom buttons out of the chrome's hiding, and dropped the `limit` tick for the limit a pinch begins on |
| P60 | `paid-sonnet`. Review: the second-strip test rerun at the test commit (aborts on `ltr-start`) and after the fix (7 of 7); `in_show_strip` checked against the signed P59 spec, public API only | 0 | none yet. The row leaves the side that points at a collapsed, closed sidebar to a touch in the split view's swipe area; Messages hosts the stock gesture, toggle and F9; `bench/inject` gained a `# keep-down` header for the held `half-open` reference |
| P99 a | subagent, executor not recorded; verified by the orchestrating session. `scroll view touches` judged each coast against `ebb_fling` for the handed velocity instead of a 500 px/s floor; 3 of 30 failed before, 0 of 30 after | 0 | none |
| P99 b | `paid-sonnet`. The self-test segfault was the demo's: the injector exited and took its virtual touchscreen while GTK still dispatched queued touch events, so `gdk_event_get_seat ()` was NULL in `gtk_main_do_event`. The replay now holds the injector (`--hold`) until 300 ms after "played". ASan found a second defect, the Wi-Fi sort read elements as pointers. 1 segfault in 40 runs before, 0 in 60 after. Review: the reference counting of the replay checked for both orders of "played" and exit | 0 | none |
| P99 c | subagent, executor not recorded; verified by the orchestrating session. `text guard attach` raced the map and the selection; the test now waits for both. 2 of 30 failed before, 0 of 60 after | 0 | none |
| P99 d | `go` (GLM-5.3), verified by the orchestrating session. Not reproduced: 0 of 30 self-test runs at a load average of 33-35 (earlier 4 of 40 and 2 of 60). A speculative fix was refused; the check now prints both velocities when it fails, its band unchanged. Review: the diff read, the print sits only in the failure branch | 0 | none |
| P89 | `paid-sonnet` (CI on Windows and macOS). Floor lowered to GTK 4.22 / Adw 1.9: Curlew's Intel macOS closure is gtk 4.22.4 / libadwaita 1.9.3 (gjsify `release.yml:573-588`), only `gtk_shortcut_trigger_create_for_menu` needed 4.24 and is guarded. Windows builds with MSYS2 UCRT64 (gcc), not the MSVC-built gvsbuild closure, because `g_autoptr` does not compile with `cl`. Follow-up for P43: ship `libpriel-0` and `Priel-0.typelib` through a package declaring `gjsify.prebuilds` | 0 | none yet |
| P41 | `paid-opus` with Fable (`anthropic/claude-fable-5-2`) | 0 | none yet |
| P87 | `paid-opus` with Fable (`anthropic/claude-fable-5-2`) | 0 | none (6T, 2026-12-05) |
| P42 | `paid-sonnet`. Review: slots renamed to `pack_start`/`pack_end`/`remove` after `GtkActionBar`; the reftest's focus-ring fade (flaky in 1 of 12 runs) and the widget tests in the display-free `core` suite (red on CI) fixed by the orchestrating session | 1 | none (6T, 2026-12-05) |
| P88 | `paid-sonnet`. Review: the pane defaults test moved out of the display-free `core` suite; the 200 % inline row, left unmeasured for want of a 2048 px monitor, measured under its own nested `headless-run --size 2560x1440` | 1 | the demo page asked for ~340 px, so in landscape on the 6T the window outgrew the screen and the sheet was cut off (the Clock page too, 399 px); demo fixed in #6, with a min-size test for every app. Sheet↔dialog crossing correct on the 6T (2026-12-06) |
| P88 fix | orchestrating session. Defect CI caught after the merge, not the agent or the local gates: the crossing test lost the focus on the slower Linux runner. Breakpoint bins hide their child for a frame, GtkWindow then moves the focus after the paint and the bin focuses its first child, and the idle that gave the focus back only won when it ran last. Now a tick callback restores it until it holds 3 frames (`e5d5850`); disabling the idle reproduced the CI order locally | 1 | none yet |
| priel#2 | Claude Opus 5.5 (Claude Code), `PrielKeyboardInset` against vibeos#58, spec `docs/design/keyboard-inset.md` written with the code: the motion values are the shell's, none is Priel's | 0 | none yet |
| P58 | `paid-sonnet`. `PrielMediaViewer` and the Photos port; the six preset values of the spec's § Additions are in the code, no literal look or motion value in the widget. Port gaps the display suite caught: the viewer's own `allow-mouse-drag`, its own haptic count in the haptics test, and `tile-gone` asserting the picture's centre (M9 shrinks it about its centre). The flick handoff gate failed on the estimator, not the widget: `analyse.py` paired event positions with frame times, so bursty events skewed `fv` by up to 20 %; fixed to a slope over event timestamps. Viewer drag frames profiled at 2 ms CPU worst case, like the pager; the 50 ms frames were load | 0 | none yet |
| catch-lights | `paid-sonnet`. Defect from the 6T (2026-12-10): rows lit on fast swipes. Two causes, both found with gdb on the failing test: a catch claimed at once and never took the implicit grab's `:active` off (`e1776d1`), and the emulated pointer's stale focus makes GTK hover the row under the stored point whenever a recycled row unmaps, in every long fling (`8d91020`, the new test failed before it) | 1 | none yet |
| touch-hover-walk | `paid-sonnet`. Defect from the 6T (2026-12-10): frames around a touch drag in Contacts took 50–67 ms. Instrumenting `drag_begin_cb` on the phone showed the touch-hover clear walked all ~11k widgets of the list (12 ms, again on release); GTK hovers only the chain under the pointer, so the walk now stops at a widget without `:hover` (`b4cfcb0`, the new visit-count test failed before it). The measured intervals did not drop visibly: the rest is layout and update cost of the first scroll, still open | 1 | none yet |
| probe-registry | `paid-sonnet`. The probe stopped walking the widget tree every frame (5–10 ms a frame on the 6T): swipe bins now register themselves (`0e8002a`). Review: the message list of `--scene` 2 built its bins without registering them, so the probe read 0 px of a 172 px flick and the gates stayed green; the preset test now checks every bin in the window is registered (`0155525`, failed with 0 of 205), fix `938e6a5` | 1 | the unregistered message list bins, found by the orchestrating session in review, not by the gates |
| P100 step 1 | `paid-sonnet`. Generated npm manifests for `@atoll-os/priel` plus four platforms (win32 deferred, Q2), `stage-prebuild.mjs`, a dlopen plus `gi://Priel` load test, and a tag-only `prebuilds.yml` with four legs. Only linux-x64 ran locally; the darwin relocation and the arm64 leg are untested until CI | 0 | none yet |
| row-css-nodes | `paid-sonnet`. Measured with a debug GTK 4.24.2 that one toggle (4 `set_state` calls, ~3.5k each) on a Contacts row costs ~14.1k `gtk_css_node_real_update_style` calls (GTK marks every following sibling invalid, `gtkcssnode.c:673`), 12.5k after hiding a closed selection check's button; a ListView toggle 14.2k to 12.5k. The remaining ~15 visible nodes per row are the next lever | 0 | none yet |
| P100 Q6 | orchestrating session, Pascal's answer 2026-12-11. darwin-x64 deferred like win32-x64: Homebrew builds no Intel bottles for new versions, so the Intel leg compiled its closure from source, first into the 6 h cap (prebuilds run 48675613733), then, with the runner's index kept, still python, cmake and openssl until `brew link` failed (run 48727745812). The target leaves `targets.mjs`, the generated facade and both workflows; the gate asserts `priel: absent` on the Intel zip. | 0 | — |
| P100 Q6 reversed | `paid-sonnet`, Pascal's answer 2026-12-16 (he tests on Intel macOS in a VM). darwin-x64 is back: the Intel legs of `prebuilds.yml` and `ci.yml` return, both macOS arches install through a copy of gjsify's `brew-install-gtk.sh` (homebrew-core pinned at `ea4f16ce44`, gtk4 4.22.4, libadwaita 1.9.3), five packages at 0.0.2. Measured only on CI | 0 | none yet |
| P100 steps 3–5 | orchestrating session with `paid-sonnet` (Lotsman release 0.8.0, `verify-payloads.yml`). gjsify #2847 lets an optional `gi://Priel?version=0&optional` import through the bundler; Priel 0.0.2 published as five packages (darwin-x64 new); Lotsman 0.8.0 ships Priel in every Linux payload and the Apple Silicon zip, #367 adds the Intel zip. Loaded half of the gate: `present` from the AppImage, the rpm and `macos-15`, `absent` as decided from Windows (v0.8.0 assets, runs 50275029514, 50276954539). The first release dry run also showed that `gjsify ship` refuses macOS zips without `@gjsify/node-gi` and the node runtimes, which Lotsman never declared | 0 | 1: the Priel import was assembled at run time, which hid it from gjsify's checks; Pascal's rule made it a literal `&optional` import and the fix went into gjsify |
| swipe target | Opus 5.6, orchestrating session, reading P14's code again. A committed `PrielSwipeBin` read the action's target after the row had settled; a list that jumped far in between had recycled the row, and the commit hit another item (row 1 swiped, 746 deleted, `/swipe-bin-motion/commit-survives-a-rebind`). The first two guesses, removing and replacing the item, did not reproduce it: GTK 4.24 drops those rows | 0 | none; no gate had a rebind during a commit |
| G1 prepared | Opus 5.6, orchestrating session. P16's and P23's agent halves and P66's script in one file; the gate split over compositors (21 minutes to 3) | 0 | the stale 72 px in `dev/device.md` and the demo's `armed` state, left behind by P69, found by looking at the screenshots |
| selection review | Opus 5.6, orchestrating session, after a read-only review by a second Opus session. Ten findings, nine right, each with a test that failed first except the click row's weak pointer. The refused touchpad scroll, the pager's freed pages, another row's menu, a freed gesture, the missing `move-cursor` handler, Space and Ctrl+A in a row's own controls | 0 | the proposed early return in `selection_changed ()` was not taken: an app that reads `n-selected` in its own handler would have read the old count. That dragging back unselects against the signed spec is Pascal's to decide in G1 |
| scroll and refresh review | Opus 5.6, orchestrating session, after read-only reviews by two Opus sessions. Thirteen fixes in `PrielScrollView`, `PrielPinnedHeader`, `PrielRefreshView`, `PrielKeyboardInset` and `PrielMessageEntry`, all but one with a test that failed first (the header table's stale entry has none) | 0 | 1: "a second finger kills the first one's scroll" was not Priel's. GTK ends a one-finger gesture while a second finger is down, and the proposed guard would have lit the row as a tap does; taken back. Catching a bounce leaves the finger without effect for hundreds of px, because the P78 curve is inverted there: that is the spec's rule and goes to Pascal in G1 |
