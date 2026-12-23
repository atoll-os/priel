# P16 — `PrielSwipeBin` review

Status: agent half done 2026-12-23, waits on Pascal (G1). The review and the verdict live in
[the session script](../../results/g1-p1-review.md), one file for P16, P23 and P66, instead of a file
per widget under `docs/design/reviews/`
Executor: `paid-opus` + Fable, then **Pascal** with the 6T · Needs: P15 · Unblocks: P26

**Goal.** Catch what tests cannot: a widget whose every state matches its reference and still
looks bolted on between real rows. The first widget sets the bar for the other two.

**Read first:** `docs/design/adwaita-vocabulary.md`, `docs/design/swipe-bin.md`.

## Material, produced by commands

```bash
R=build/review/swipe-bin
./dev/variants.sh all -- ./dev/screenshot.sh scene-2 $R/%s/
GTK_DEBUG=invert-text-dir ./dev/screenshot.sh scene-2 $R/rtl/
./dev/screenshot.sh scene-2 $R/large-text/ --text-scale=2
./dev/gates.sh visual a11y 2>&1 | tail -30 > $R/gates.txt
./dev/headless-run --size 360x740 -- build/demo/priel-demo --scene=2 --probe=$R/p.csv --replay=bench/traces/flick.trace
python3 -I bench/analyse.py $R/p.csv > $R/motion.txt
```

`scene-2` renders every state through `--state=`: rest, 20 px, 40 px, armed and exiting on each
side, collapsing, in a boxed list (first, middle, last row) and in a plain list. The material
stays under `build/`; it is reproducible and not committed.

## The review

`docs/design/reviews/swipe-bin.md`: one line per clause of the spec — holds, or a defect with the
screenshot that shows it. Then, beyond the spec:

- Does the row still belong to its list — separator, corners, focus ring, hover and pressed
  states untouched?
- Next to a stock `AdwActionRow`, does the icon align with a prefix?
- Would a libadwaita maintainer recognise every value? Name any that feels imported.
- Is "armed" legible in high contrast and in dark?

A defect goes back to P14 as a list; a defect in the spec re-opens P13. Count the rounds in
`docs/results/ai-log.md`.

**Pascal, on the device:** scene 2 for five minutes; a subjective line in `docs/results/` and, if
it is right, the sign-off. Left over from P15, checked here by hand: Shift+F10 on a focused row in
the demo opens the swipe actions as a menu (P15's test checks the menu model, not the key in the
running demo). Also here: P08's arbitration rule (decision 0001, rule 1 against rule 3 on VibeOS)
and the retest of the five haptic events.

## Gate

```bash
grep -c '^Signed off P16: ' docs/results/g1-p1-review.md    # 1, written by Pascal
```
