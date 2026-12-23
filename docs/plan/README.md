# Priel — the remaining work

Written 2026-12-09 (Opus, orchestrating session) on Pascal's request to plan everything still
open on Priel. This file decides **the order** of all open work across
[v0](v0/README.md), [v1](v1/README.md), [v2](v2/README.md), [v3](v3/README.md) and P2 (concept
§8.3). A phase file still decides **what** its phase does and when it is done; where this file and
an older README disagree on order or status, this file wins.

## Rules that carry over

- Executors as in v0's legend: **S** `paid-sonnet`, **F** `paid-opus` with Fable, **O**
  `paid-opus` without Fable, **P** Pascal. New: **G** an OpenCode Go agent (`go`), for S work
  while the Claude window is above 90 %. A G result is verified by the orchestrating session at
  the artifact (diff read, gates rerun), never at the report.
- At most three agents at once, each in its own worktree on `phase/pNN`; at most one F at a time.
  Check `kontingent` before each dispatch, the `7d-fable` line before an F.
- Every package ends on the 6T with something Pascal can see or feel (v2, "Feel first"). A spec
  is signed by the orchestrating session ([0008](../decisions/0008-delegated-spec-sign-off.md));
  Pascal tests the result.
- `dev/gates.sh` in full before every push. A known flake (P99) may be cleared by rerunning that
  one test, nothing else.
- Every phase appends its row to `docs/results/ai-log.md` (v0 rule 8). A verified phase updates
  werkstatt's `docs/projects/adwaita-extension-upstream-candidates.md`. Agents file nothing
  upstream.
- Floor: GTK ≥ 4.22, libadwaita ≥ 1.9 (P89). The older "4.24 / 1.10" in v2's README is
  superseded.
- Releases, npm publishing and tags only on Pascal's yes.

## Where things stand

Done and accepted on the 6T: v0 P00–P07, P09–P15, P17–P22, P32, P33; v1 P41, P42, P87, P88,
P89; v2 P50–P56, P61–P63, P67–P86 (P75 not run, by decision). P43 is merged
(JumpLink/lotsman#146, 2026-12-08); Priel stays optional at runtime there. Since P100 (done
2026-12-18, Priel 0.0.2 on npm) Lotsman 0.8.0 ships it in every Linux payload and on macOS;
Windows runs without it (Q2).

As of 2026-12-23, waves 1 and 2 are done. The next gate is G1, and its script is ready:
[g1-p1-review.md](../results/g1-p1-review.md).

| Open | Status | Waits on |
|---|---|---|
| [P98](v3/p98-list-jump.md) list jump | fixed in code 2026-12-10 | G1, the feel |
| [P58](v2/p58-media-viewer.md) media viewer | built 2026-12-10, Photos uses it | G1, the feel |
| [P60](v2/p60-sidebar-gesture.md) sidebar gesture | built 2026-12-10 on libadwaita's own gesture (P59), no Priel type | G1, the feel |
| [P16](v0/p16-swipe-bin-review.md) swipe review, decision 0001's rule 2 | agent half done 2026-12-23 | G1 |
| [P23](v0/p23-gallery-review.md) gallery review | agent half done 2026-12-23 | G1 |
| [P66](v2/p66-device-review.md) the P1 review | script ready | G1 |
| [P99](v3/p99-gate-flakes.md) d, the fourth gate flake | instrumented 2026-12-10, not reproduced | a recurrence |
| P25 baselines R and A | open | Pascal, G2 |
| P26–P29 Curlew | open | G1 (16, 23) |
| P40, P90–P97 Reminder, Curlew, npm | open | P26 |
| P30 Messaging showcase | proposal | its developer's yes, P29 |
| P101, P102 time picker ([spec](../design/time-picker.md)) | built 2026-12-23, ahead of P66 because Clocks waits for it (#22); the date picker is not specified | the roll's feel, on a device |
| P2: P103–P109 | not phased | P66 accepted |
| P110 API 0 and the first release | — | P16, P66, Pascal's yes |

## What this plan decides

The orchestrating session takes these under 0008. Pascal can overturn any of them; nothing
below has been built on them yet.

1. **Feel first is satisfied.** Its condition was "after P71 and Pascal's verdict on it". His
   verdicts since: all three P73 demos felt good (P75, 2026-11-30), P76–P85 without defect on the
   6T (2026-12-05). So the paused phases resume.
2. **P57/P58 are an extraction, not an invention.** The Photos app (P73, P82) already has a
   working viewer that grows from its tile. P57 specifies `PrielMediaViewer` from that viewer
   (an O draft, a Fable revision), P58 moves it into `src/` and Photos uses it.
3. **P64 and P65 are superseded by P73.** The demo is an app suite, not a catalogue; presets 7
   to 14 are not built, and their numbers are retired. Instead each build phase puts its widget
   into an app of the suite and into the self-test, as P71 and P82–P85 did.
4. **P66 reviews the app suite**, with the sidebar and the viewer in it, instead of P65's presets.
5. **P72 and P31's stutter half are closed.** P72/P74 measured the cause on the 6T and Pascal
   confirmed on 2026-12-05 that both stutters are gone. That leaves P26 needing only P16 and P23.
6. **Packaging is its own phase, P100**, so Curlew and Lotsman do not wait for the reviews to
   start on the part that is pure build work.

## What needs Pascal

| | What | Unblocks |
|---|---|---|
| **D1** | per-platform native npm packages carrying libpriel: **yes** (Pascal, 2026-12-10) | P100 → P43, P26 |
| **G1** | one device session: P16 (rule 2 of 0001 confirmed or changed), P23, P58 and P60 felt, P98 confirmed, P66 | P26, P110 |
| **G2** | one device session: P25's runs R and A (needs `sudo` for input-boost), P28 Curlew, P43/P91/P94/P96 in their apps, P29 | v0 done, P97 |
| any time | filing A7, A8, A9, G12 and the viewer upstream; the list-jump recording if P98 cannot reproduce it | — |
| releases | P43's Lotsman release, P97's npm deprecation, P110's tag | — |

## The waves

**Wave 0, now, orchestrating session.** This file, the status lines it changes, the missing P86
row in the ai-log.

**Wave 1, now, parallel (two S or G, one F).**

| P | Phase | By | Needs |
|---|---|---|---|
| [98](v3/p98-list-jump.md) | The list jumps while scrolling, reproduced and fixed | S | — |
| [99](v3/p99-gate-flakes.md) | The three gate flakes, fixed or isolated | S | — |
| [59](v2/p59-sidebar-gesture-spec.md) | `PrielSidebarGesture` spec; it names the app that hosts it | F | — |

**Wave 2, as their needs land.**

| P | Phase | By | Needs |
|---|---|---|---|
| [60](v2/p60-sidebar-gesture.md) | `PrielSidebarGesture`, built, in its host app | S | 59 |
| [57](v2/p57-media-viewer-spec.md) | `PrielMediaViewer` spec, from Photos' viewer | O, F | 59 signed (the F slot) |
| [58](v2/p58-media-viewer.md) | `PrielMediaViewer`, built; Photos uses it | S | 57 |
| [100](v3/p100-packaging.md) | libpriel and its typelib in every Lotsman payload (deb, rpm, AppImage, arm64 deb, macOS, Windows); the work sits in gjsify and lotsman, per werkstatt's "fix at the core" | S | D1 |

**G1** follows wave 2. **Wave 3** follows G1 and P100:

| P | Phase | By | Needs |
|---|---|---|---|
| [43](v1/p43-lotsman-composer.md) | #146 merged | S, P | 100 |
| [26](v0/p26-curlew-packaging.md) | Priel inside Curlew's builds | S | 16, 23, 100 |
| [27](v0/p27-curlew-integration.md) | Curlew uses the three widgets | S | 26 |
| [40](v1/p40-task-row.md) | Reminder's `TaskRow` on `PrielSwipeBin` | S | 26 |
| 90, 91 | Task and source widgets: spec, built, Reminder switches | F, S | 26; 91 also 40 |
| 92, 93, 94 | Calendar: geometry in C, spec, built, Reminder and Curlew switch | S, F, S | 26 |
| 95, 96 | Board: spec, built, Reminder switches | F, S | 26 |

**G2** follows wave 3. Then [P29](v0/p29-verdict.md) (v0 done), P97 (the last adwaita-extended
release, npm deprecation), [P30](v0/p30-messaging-showcase.md) if its developer agrees, and P110.

**Wave 4, P2**, from concept §8.3, once P66 is accepted. Each gets its file when it can start.

| P | Phase | By | Note |
|---|---|---|---|
| 101, 102 | Date and time pickers: spec, built | F, S | an upstream-log entry first (a libadwaita candidate); the spec carries its retirement |
| 103 | False-touch rejection for a full-screen directional swipe | S | Ebb only; consumer the dialer's answer view |
| 104 | Back-gesture progress from the shell into the app | O | a Wayland protocol with VibeOS: spike in the VibeOS fork, PR there (agents may) |
| 105 | Sheet detents | P, then S | an upstream discussion first; built only if `AdwBottomSheet` cannot grow them |
| 106 | Reorder by drag after a long press | S | a spike first: does GTK's drag and drop on touch cover it |
| 107 | Press-slide-release selection in a menu | S | Ebb and Priel, behaviour only |
| 108 | A menu with a preview card | F, S | on Reminder's and Curlew's demand |
| 109 | Input prediction | S | Ebb, experimental, off by default, judged by the harness only |
| 110 | API 0 frozen, the first release | S, P | needs P16 (decision 0001 final) and P66 |

**Fable order:** 59 → 57 → 90 → 93 → 95 → 101 → 108.

```
now        98 · 99 · 59(F)
wave 2     59 → 60 · 59 → 57(F) → 58 · D1 → 100
G1         60, 58, 98 → 16, 23, 66 (Pascal)
wave 3     100 → 43 · 16 + 23 + 100 → 26 → 27, 40, 90 → 91, 92 → 93 → 94, 95 → 96
G2         27, 91, 94, 96 → 25, 28, 29 (Pascal) → 97, 30, 110
wave 4     66 → 101 … 109
```
