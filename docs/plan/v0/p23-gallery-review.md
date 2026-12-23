# P23 — Gallery and widget review

Status: agent half done 2026-12-23, waits on Pascal (G1). The review and the verdict live in
[the session script](../../results/g1-p1-review.md), one file for P16, P23 and P66, instead of a file
per widget under `docs/design/reviews/`
Executor: `paid-opus` + Fable, then **Pascal** with the 6T · Needs: P22 · Unblocks: P26

**Goal.** One review for everything P16 did not cover: the context menu, pull to refresh, the
demo as a product, and the screenshots as the library's public face.

**Read first:** `docs/design/adwaita-vocabulary.md`, `docs/design/demo.md`,
`docs/design/context-bin.md`, `docs/design/refresh-view.md`.

## Material

`build/review/gallery/<variant>/` from P22's gate (light, dark, high contrast, high-contrast
dark, RTL, large text), `docs/screenshots/`, and the output of
`./dev/gates.sh visual a11y 2>&1 | tail -40`.

## The review

`docs/design/reviews/gallery.md`: per spec clause — holds, or a defect with its screenshot.
Then beyond the specs:

- **One language.** Do the swipe row and the refresh view say "armed" the same way? Do all three
  widgets sit in their lists like stock rows?
- **Pull to refresh.** Does the gap look like part of the page under a header bar, in dark, in a
  sidebar? Is the spinner where an Adwaita user expects progress?
- **Context menu.** Arrowless, start-aligned, at the press point; the row highlighted while it is
  open; identical from all four paths.
- **The demo.** Would it pass as a GNOME app: spacing on the grid, type classes only, a header
  bar that behaves, nothing that explains itself with a paragraph?
- **The screenshots.** Flathub's guidelines, line by line; real content; captions that say what
  the picture shows.
- **Material check.** Name anything that reads as borrowed from Android. There should be nothing.

Defects go back to P14, P18, P21 or P22 as a list; a defect in a spec re-opens that spec phase.
Count the rounds in `docs/results/ai-log.md`.

**Pascal, on the device:** scenes 3 and 6, and one subjective line per scene in `docs/results/`.

## Gate

```bash
grep -c '^Signed off P23: ' docs/results/g1-p1-review.md    # 1, written by Pascal
```
