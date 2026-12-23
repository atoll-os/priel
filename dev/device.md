# Running a Priel binary on the OnePlus 6T

The one way to build and start a Priel binary on the phone. How to reach the device (Wi-Fi only,
the SSH service is off by default, which user, the keyring and keyguard caveats) is in werkstatt's
`docs/workstation/oneplus-vibeos.md`; read it first. This file holds no host name, address or
credential: `PHONE` below stands for whatever that document tells you to use.

The phone runs Debian sid with GTK 4 and libadwaita. There are two ways to a binary: on the phone
(sections 1 and 2), which needs its build tools and `sudo`, or in a container on the workstation
(section 1a), which needs neither. A new system image has no build tools.

**The library comes from the package** `libpriel-0-0` in Atoll's archive, and `apt` updates it. Never
install `libpriel` into `~/.local` on the phone: its session puts `~/.local/lib` first
(`~/.config/environment.d/60-local-prefix.conf`), so a copy there hides the package from every app. On
2026-12-23 Calls still ran on a 0.0.1 from twelve days before, with 0.0.3 installed. What an app loads:

```bash
grep -h -o '/.*libpriel[^ ]*' /proc/$(pgrep -x gnome-calls)/maps | sort -u
```

## 1. Once: the build tools on the phone

```bash
ssh user@PHONE
sudo apt install meson gcc libgtk-4-dev libadwaita-1-dev python3 rsync
```

## 1a. Or: the demo from a container

The demo carries its own copy of the code, so it needs no library beside it. From a checkout, about 15
minutes under emulation (`qemu-user-static`), most of it for the packages:

```bash
mkdir -p /tmp/priel-arm64
podman run --rm --platform linux/arm64 -v "$PWD":/src:ro,z -v /tmp/priel-arm64:/out:Z debian:sid sh -ec '
  apt-get update -qq
  apt-get install -y -qq --no-install-recommends meson gcc libc6-dev gettext libgtk-4-dev \
    libadwaita-1-dev desktop-file-utils appstream python3
  meson setup /tmp/b /src --prefix=/home/user/.local --buildtype=release -Dtests=false \
    -Dexamples=true -Ddocumentation=false -Dintrospection=disabled -Dvapi=disabled
  meson compile -C /tmp/b
  DESTDIR=/out meson install -C /tmp/b --no-rebuild'
```

Copy `bin` and `share` from `/tmp/priel-arm64/home/user/.local` to `~/.local` on the phone, and
nothing else.

## 2. Every time: copy the source and build

From the Priel checkout on the workstation:

```bash
rsync -a --delete --exclude '/build*' --exclude '/.git' ./ user@PHONE:priel/
ssh user@PHONE 'cd priel && meson setup build-device -Dintrospection=disabled -Ddocumentation=false \
    -Dtests=true -Dexamples=true && meson compile -C build-device'
```

`--reconfigure` is needed instead of a fresh `setup` when `build-device` already exists.

## 3. Check it starts

```bash
ssh user@PHONE 'priel/build-device/demo/prototypes/priel-arbitration --version'
```

This prints one line, `priel-arbitration <version> (behaviour layer <n>)`, and needs no display.

## 4. Start it on the screen

The session runs on the phone's own display, so start the program from a shell inside that
session, or point an SSH shell at it:

```bash
ssh user@PHONE
export XDG_RUNTIME_DIR=/run/user/$(id -u)
export WAYLAND_DISPLAY=wayland-0          # `ls $XDG_RUNTIME_DIR` shows the socket if it differs
priel/build-device/demo/prototypes/priel-arbitration
```

Unlock the phone first. Touch is the only input that counts: a mouse is not the test.

## 4a. Measure without taking the screen

Section 4 puts the window where the person is looking and steals the focus, so a measurement run
uses `dev/headless-run` on the phone instead. Two device facts:

```bash
ssh user@PHONE
export XDG_RUNTIME_DIR=/run/user/$(id -u)
export PATH=/opt/gnome-mobile/bin:$PATH   # VibeOS keeps GNOME out of the default PATH
cd priel-p72 && dev/headless-run --size 360x740 -- bench/inject --self-test \
  bench/traces/vertical-scroll.trace
```

`headless-run` picks `gnome-shell --headless` here: the gnome-mobile `mutter` looks for its plugin
under `/usr/lib/aarch64-linux-gnu/mutter-51/plugins`, where VibeOS has none, and exits at once.
`gnome-shell` takes the same four options and owns the same bus names, RemoteDesktop included, so
`bench/inject` and `--replay` work. Before this, `--replay` had been written off as impossible on
the phone (`docs/results/2026-11-28-device-notes.md`).

**One compositor per probe run.** Two runs in one `headless-run` lose the second injection: the
injector's primed touch slot is still down when the next session starts, its touch-down is
swallowed, and the probe records a run with zero events and zero travel. The median over repeats
hides it, so check `events` per CSV, not just the aggregate.

## Scene 3, the refresh view

Run the demo's scene 3 the same way as in section 4:

```bash
priel/build-device/demo/priel-demo --scene=3
```

On the phone, with a finger only:

- Pull the list down from its top: it follows with resistance from the first pixel. After 144 px of
  finger the indicator arms (a short haptic, if the device has one). Lift: it refreshes once.
- Lift before the tick: nothing happens and the list returns.
- Scroll the list down, then press Ctrl+R on a keyboard (or use the scene's refresh action): the
  floating indicator appears at the top, the rows do not move.
- Record the three observations in `docs/results/g1-p1-review.md`, part 3. A pull that does nothing, or two
  refreshes from one pull, is a defect.

## Scene 1, the scroll view (P33 measurement, prepared, not yet run)

The P31 runs again with the demo's long list in `PrielScrollView` (`--scroll-view` on scene 1;
without the flag scene 1 is the stock comparison). Run on the phone from
the shell of the session, under the same trace as the stock row of P31:

```bash
priel/build-device/demo/priel-demo --scene=1 --scroll-view --probe=/tmp/p.csv --replay=bench/traces/fling.trace
python3 -I bench/analyse.py /tmp/p.csv \
  --assert handoff=0.9..1.1 --assert coast_500=436.5.. \
  --assert coast_1000=471.6.. --assert coast_2000=471.6..
```

Then flick the list by hand ten times, with a finger only, once with Scroll View on and once with
it off. Log both rows beside the P31 rows in `docs/results/`, and state whether the gap closed.
The headless run is not the device: do not copy its numbers over.

## 5. Turn the SSH service off again

```bash
sudo systemctl disable --now ssh
```

## What to record in the session

`docs/results/g1-p1-review.md` is the script of the next device session and holds the answers.
For the haptics, run each of the five events once and note by feel whether it vibrates and whether
`armed` is distinct from `commit`; correct the map in `docs/haptics.md`:

```bash
for e in selection armed commit long-press limit; do
  priel/build-device/behaviour/tests/haptics-fire $e; sleep 2
done
```
