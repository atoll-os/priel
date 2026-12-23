#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Pascal Garber
# SPDX-License-Identifier: MIT
#
# gates.sh [--builddir DIR] [--jobs N] [suite...]
#
# No suite: every commit gate, in order. With suites (core, display, a11y, visual, introspection,
# bench): configure, build and run just those. display, a11y and visual run under dev/headless-run.
# A skipped test is a failure. CI runs this same script.
#
# The display tests wait for injected touches in real time and share one compositor's pointer, so
# meson runs them one by one. --jobs N splits them over N compositors, each with its own TMPDIR,
# because the tests write their traces under fixed names. The default is two per five cores, at
# most eight: a test waits far more than it computes, but a loaded machine skews its velocities.
# One compositor and its test take about 500 MB, so 1 GB of free memory each is the other limit.
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")/.."
BUILD=build
JOBS=$(($(nproc) * 2 / 5))
[ "$JOBS" -ge 1 ] || JOBS=1
[ "$JOBS" -le 8 ] || JOBS=8
FREE_GB=$(awk '/^MemAvailable:/ { print int ($2 / 1048576) }' /proc/meminfo 2>/dev/null || true)
[ -z "$FREE_GB" ] || [ "$JOBS" -le "$FREE_GB" ] || JOBS=$((FREE_GB > 0 ? FREE_GB : 1))
while :; do
  case "${1:-}" in
    --builddir) BUILD="${2:?--builddir needs a directory}"; shift 2 ;;
    --jobs) JOBS="${2:?--jobs needs a number}"; shift 2 ;;
    *) break ;;
  esac
done
[[ "$JOBS" =~ ^[1-9][0-9]*$ ]] || { echo "gates: --jobs needs a number of 1 or more" >&2; exit 2; }
SUITES=("$@")

setup_args=(-Dintrospection=enabled -Ddocumentation=true -Dtests=true -Dexamples=true)
if [ -f "$BUILD/build.ninja" ]; then
  meson setup --reconfigure "$BUILD" "${setup_args[@]}"
else
  meson setup "$BUILD" "${setup_args[@]}"
fi
meson compile -C "$BUILD"

run_core() { # run_core suite...
  local args=() have=0 s
  for s in "$@"; do
    if [ -n "$(meson test -C "$BUILD" --no-rebuild --list --suite "$s" 2>/dev/null)" ]; then
      args+=(--suite "$s"); have=1
    else
      echo "gates: suite '$s' has no tests yet" >&2
    fi
  done
  [ "$have" = 1 ] || return 0
  meson test -C "$BUILD" --no-rebuild --logbase gates-core "${args[@]}" --print-errorlogs || return 1
  no_skips core
}

no_skips() { # no_skips <log>
  local log="$BUILD/meson-logs/gates-$1.json"
  [ -s "$log" ] || { echo "gates: no log $log" >&2; return 1; }
  ! grep -q '"result": "SKIP"' "$log" || { echo "gates: a skipped test is a failure" >&2; return 1; }
}

run_shard() { # run_shard <n>
  local names
  mapfile -t names <"$SHARDS/$1"
  [ ${#names[@]} -gt 0 ] || return 0
  mkdir "$SHARDS/tmp-$1"
  TMPDIR="$SHARDS/tmp-$1" ./dev/headless-run -- meson test -C "$BUILD" --no-rebuild \
    --logbase "gates-$1" --print-errorlogs "${names[@]}" || return 1
  no_skips "$1"
}

run_headless() { # run_headless suite...
  local count i rc=0 pids=()
  SHARDS=$(mktemp -d)
  trap 'rm -rf "$SHARDS"' EXIT
  # Bash starts background jobs with SIGINT ignored, so Ctrl-C would leave the compositors behind.
  trap 'trap - INT; kill 0' INT
  count=$(dev/lib/shard-tests.py "$BUILD" "$JOBS" "$SHARDS" "$@")
  echo "gates: $count tests of $* on $JOBS compositors"
  rm -f "$BUILD"/meson-logs/gates-[0-9]*
  for i in $(seq "$JOBS"); do
    run_shard "$i" >"$SHARDS/out-$i" 2>&1 & pids+=($!)
  done
  for i in $(seq "$JOBS"); do
    if wait "${pids[i - 1]}"; then
      grep -E '^(Ok|Expected Fail|Fail|Timeout):' "$SHARDS/out-$i" | tr -s ' \n' ' ' | sed "s/^/gates: compositor $i: /;s/$/\n/"
    else
      rc=1
      echo "gates: compositor $i FAILED"
      cat "$SHARDS/out-$i"
    fi
  done
  # Every listed test must have run once: a name meson no longer finds would vanish silently.
  i=$(cat "$BUILD"/meson-logs/gates-[0-9]*.json | wc -l)
  [ "$i" -eq "$count" ] || { echo "gates: $i of $count tests ran" >&2; rc=1; }
  return "$rc"
}

if [ ${#SUITES[@]} -eq 0 ]; then
  # The cheap checks first: they fail in seconds.
  node dev/prebuilds/generate-platform-packages.mjs --check
  uvx reuse lint
  clang-format --dry-run --Werror $(git ls-files -co --exclude-standard '*.c' '*.h')
  msgfmt --check --statistics po/de.po -o /dev/null
  run_core core
  run_headless display a11y visual
else
  plain=() headless=()
  for s in "${SUITES[@]}"; do
    case "$s" in
      display|a11y|visual) headless+=("$s") ;;
      *) plain+=("$s") ;;
    esac
  done
  [ ${#plain[@]} -eq 0 ] || run_core "${plain[@]}"
  [ ${#headless[@]} -eq 0 ] || run_headless "${headless[@]}"
fi
