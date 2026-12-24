# P99 — The gate flakes

Status: three fixed (2026-12-09/10: a `a2352f6`, b `d772886`, c `fef581f`); the fourth not reproduced, instrumented (2026-12-10), open; a fifth pair seen once (2026-12-24, e)
Executor: `paid-sonnet` (or `go`, verified by the orchestrating session) · Needs: — · Unblocks: three agents at once without rerun noise

**Goal.** `dev/gates.sh` passes or fails on the code, not on chance. Three tests fail now and
then and are cleared by a rerun. Each one gets fixed, or isolated with its cause written down,
before more parallel work lands on `main`.

| Test | How it fails | Seen |
|---|---|---|
| `scroll view touches` | a fling measured at 480 px/s against a 500 px/s floor | now and then, locally |
| the demo's `--self-test` | a segfault after "photos tap": `GtkScrolledWindow` measures a freed child under `AdwViewStack`, in `gtk_widget_get_request_mode` | about 1 run in 14 (v2 README, P86 note) |
| `text guard attach` | SIGABRT after "Duplicate call to gdk_frame_timings_presented()" | now and then, locally |
| the self-test check "a flick on a running fling is its own velocity" | fails under load; found by P99b. Hypothesis, unproven: mutter stamps the injected touches at its own processing time, and load skews the event-time base the release velocity is measured in (`src/priel-scroll-view.c:978`) | 4 of 40 runs before P99b's fix, 2 of 60 after, at a load average up to 23; 0 of 30 on 2026-12-10 at a load average of 33-35, the values print in place for the next failure (that batch's one failing run failed the back swipe checks instead, once) |
| e: `scroll view press feedback` (fling-lights-no-hover) and `selection mode display: drag-selects/view` | in one gate, on the same compositor: a row `:active` for 4 frames before the claim, and a row activated by the release after a long press that did open the mode. No code of either had changed. A stalled main loop is not the cause: with random stalls of up to 300 ms both pass 32 of 32, and up to 600 ms misses the long press but activates nothing. **Solved 2026-12-24.** It came back in `release-activates-nothing/box`, and the print said: activated before the long press, with nothing selected. It was the injector's priming touch at 0,0, which a client that binds `wl_touch` in time takes for a tap on its first row. Proof: a second priming touch at 0,0 gives this failure every time (2 of 2), one at -100,-100 never does (4 of 4), and the self-test still finds its touchscreen. The touch is off the monitor now. That it also explains the `:active` row is likely, not shown | twice, 2026-12-24, the first time at a load average of 25 to 30; 0 of 40 each afterwards. The second test now prints when the activation came |

**Read first:** `tests/meson.build` (the three tests), `dev/gates.sh`, `dev/headless-run`, the
v2 README's P86 note, and each failing test's source.

## How

- **Measure the rate first.** Run each test 30 times in a loop under `dev/headless-run` and
  count. A flake that does not show in 30 runs gets 100. The report gives the rate before and
  after for each.
- **`scroll view touches`:** find out whether 480 is the velocity tracker on a slow machine (event
  times against frame times) or a real edge. Fix the test's timing (injected event times rather
  than the clock) or the tracker. Lowering the floor is not a fix.
- **The self-test segfault:** get a backtrace (`G_DEBUG=fatal-criticals`, `catchsegv` or gdb in
  batch mode under `headless-run`) and reduce it to the smallest program that crashes. If the
  smallest program uses only GTK and libadwaita, it is their bug: work around it in the demo (the
  order the page is torn down in, for example), and write the reproducer for werkstatt's upstream
  log. Priel and the demo never call into freed widgets themselves.
- **`text guard attach`:** `gdk_frame_timings_presented` called twice for one frame happens in
  GDK under the headless compositor. Find out whether the test triggers it (two frame clocks, a
  surface remapped inside a frame) and change the test if so; otherwise the same reproducer and
  log entry as above, and the test made independent of presentation timing.

## Gate

```bash
./dev/gates.sh
for i in $(seq 30); do ./dev/headless-run -- meson test -C build '<test>' >/dev/null || echo FAIL $i; done
```

- 30 consecutive runs of each of the three tests without a failure, shown in the report.
- A cause in GTK or libadwaita: the reproducer is in the report, and the workaround carries a
  comment naming it.

Append the ai-log row.
