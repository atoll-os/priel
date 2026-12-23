#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Pascal Garber
# SPDX-License-Identifier: MIT
"""shard-tests.py BUILDDIR N OUTDIR SUITE...

Splits the tests of the suites into N lists, OUTDIR/1 .. OUTDIR/N, that take about the same time.
A test's time comes from the last gate's logs in BUILDDIR; without one, a display test counts as ten
of the others, which is their measured ratio. A list may be empty when there are fewer tests than N.
"""

import json
import pathlib
import subprocess
import sys


def last_durations(build):
    seen = {}
    for log in sorted((build / "meson-logs").glob("gates-*.json"), key=lambda p: p.stat().st_mtime):
        for line in log.read_text().splitlines():
            test = json.loads(line)
            seen[test["name"].split(" - ")[-1]] = test["duration"]
    return seen


def main():
    build, count, out, suites = pathlib.Path(sys.argv[1]), int(sys.argv[2]), pathlib.Path(sys.argv[3]), sys.argv[4:]
    listed = subprocess.run(
        ["meson", "test", "-C", str(build), "--no-rebuild", "--list", *(a for s in suites for a in ("--suite", s))],
        check=True, capture_output=True, text=True,
    ).stdout.splitlines()
    known = last_durations(build)
    tests = {}
    for line in listed:
        suite, sep, name = line.partition(" - ")
        if sep:
            tests[name] = known.get(name, 10.0 if "display" in suite.split("+") else 1.0)
    shards = [[0.0, []] for _ in range(count)]
    for name, seconds in sorted(tests.items(), key=lambda t: -t[1]):
        shard = min(shards, key=lambda s: s[0])
        shard[0] += seconds
        shard[1].append(name)
    for i, (_, names) in enumerate(shards, 1):
        (out / str(i)).write_text("".join(n + "\n" for n in names))
    print(len(tests))


if __name__ == "__main__":
    main()
