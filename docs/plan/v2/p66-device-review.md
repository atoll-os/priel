# P66 — The P1 review, with the device in hand

Status: script ready 2026-12-23, [g1-p1-review.md](../../results/g1-p1-review.md); waits on Pascal (G1)
Executor: Pascal, prepared by `paid-opus` + Fable · Needs: P58, P60 (P65 is superseded by P73) · Unblocks: —

**Goal.** Pascal tries the eight P1 blocks on the OnePlus 6T in one sitting and says, per block,
whether it is right. He decided on 2026-11-27 that P1 is built first and tested at the end: this
is that end. One session, eight verdicts, not eight appointments.

The agent's part is before and after: build the script he follows, and turn what he says into
defects. The verdicts are his and are never written for him.

**Read first:** `docs/design/demo.md` in its P64 revision; `docs/design/touch-arbitration.md`;
each block's spec, for the one or two things its author was least sure of;
`docs/plan/v0/p16-swipe-bin-review.md` and `docs/results/2026-11-26-device-notes.md` — the format
of a device session that worked, and the kind of sentence that came out of the last one ("zu
träge", "hakelig"). Those sentences, not a rating, are the output to aim for.

## Before: the script

`docs/results/2026-11-27-p1-review.md` (or the date of the session), prepared with:

- **The install line.** The demo on the 6T as `docs/results/2026-11-26-device-notes.md` and
  `dev/device.md` describe it, with the commit it was built from.
- **One page per block**, in the order the script wants them tried, each with: what to do, what
  should happen, the one or two questions its spec was unsure about, and blank space.
  Eight blocks is already long — the questions are the ones whose answer changes code, not every
  decision that was made.
- **The comparison pages.** Where a VibeOS app does the same thing by hand (paging in the dialer,
  selection in contacts, the sidebar in files, the viewer in software), the script says to open
  that app and try both. A block that is worse than the thing it replaces is the finding that
  matters most, and it is only visible side by side.
- **The arbitration page.** The contested touches from `docs/design/touch-arbitration.md`, as
  things to do rather than rows to read: a horizontal drag on a row inside a paged view, a long
  press on a row that has both a menu and selection mode, an edge swipe where the compositor also
  listens, a diagonal drag in the viewer. P50 decided these on paper; this is the first time a
  thumb tests them.
- **The P16 question, if it is still open.** Decision 0001's rule is still Pascal's to confirm,
  and several P1 blocks were written under it. If P16 has not happened by this session, fold its
  question into this script rather than waiting for a second sitting.
- **Preferences off and on**, where a block has a switch, so the comparison is one tap.

## During

Pascal's. He writes in the script or says it; nothing is interpreted while he is still talking.

## After: the defects

- Every sentence he said, verbatim, in `docs/results/<date>-p1-review.md` — German where he said
  it in German. The summary comes after the quotes, never instead of them.
- One row per block in a verdict table: accepted, accepted with defects, or rejected. His words
  decide which; an agent that writes "accepted" over a complaint has broken the only rule of this
  phase.
- Each defect as its own entry: the block, what he saw, what the spec said should happen, and
  which file is wrong — the spec or the build. A defect in a spec goes back to that spec's F
  phase; a defect in a build goes to its S phase. Both get a phase number here, so the next
  session knows what it is picking up.
- Anything he asks for that no block covers goes to the concept's P2 list in werkstatt
  (`docs/projects/adwaita-extension-concept.md` §8.3), not into a P1 phase. Scope creep after a
  device session is how v0's five blocks nearly became nine.
- The upstream notes the build phases collected (A7, A8, A9, G12) go into werkstatt's
  `docs/projects/adwaita-extension-upstream-candidates.md` with what the session showed. Agents
  file nothing upstream; Pascal does that by hand if he wants to.
- A row in `docs/results/ai-log.md`, as rule 8 requires, for this phase and for the review rounds
  the eight blocks cost.

## Gate

```bash
test -f docs/results/$(date +%F)-p1-review.md || ls docs/results/*-p1-review.md
grep -c '^| ' docs/results/*-p1-review.md          # the verdict table exists
! grep -inE 'tbd|todo|open question' docs/results/*-p1-review.md
grep -c '^Signed off P66: ' docs/results/*-p1-review.md  # 1, written by Pascal
```

Eight blocks have a verdict in Pascal's words. Every defect names its phase. Nothing he said is
summarised away, and nothing he did not say is written down.
