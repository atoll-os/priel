# P100 — libpriel in every Lotsman payload

Status: done 2026-12-18 — D1 taken (Pascal, 2026-12-10: per-platform native npm packages, yes), Q1–Q6
answered (§ What needs Pascal): Windows is deferred (Q2); darwin-x64 was deferred (Q6) and is back since 2026-12-16, so this phase builds five packages (facade + four platforms), not six.
Step 1 (priel) built on `feat/p100-prebuilds`, 2026-12-11: generator, staging, load test and the `prebuilds` workflow (prebuilds run 48741664719 green). Step 2 done 2026-12-12: npm org `atoll-os` created, four packages published by hand as 0.0.1, trusted publisher `atoll-os/priel` / `prebuilds.yml` set (at that point the workflow did not publish). Step 3 in gjsify #2820, released in 0.64.70; the optional `gi://Priel?version=0&optional` import needed gjsify #2847 (`0.64.73-next.414`).
Step 4 done 2026-12-18: Priel 0.0.2 on npm as five packages (darwin-x64 new, trusted publisher set), install and `gi://Priel` load test green from the registry. Lotsman ships it from v0.8.0 (JumpLink/lotsman#361, #364): deb, arm64 deb, rpm, AppImage and the Apple Silicon zip carry Priel, release.yml asserts it per payload. The Intel zip carries it since #367, from the next Lotsman release.
Gate, loaded half, on the v0.8.0 assets: AppImage and the unpacked rpm print `lotsman: priel: present` under `headless-run`; `verify-payloads.yml` (#368, runs 50275029514, 50276954539) sees `present` on `macos-15`, `absent` on `macos-15-intel` (v0.8.0 predates #367) and `absent` on `windows-latest` with the app started. Not run: the amd64 deb install (same files as the rpm) and the arm64 deb on the phone (Pascal's device session).
Step 5: pointer bumps in werkstatt. `prebuilds.yml` now publishes the five packages itself on a `v*` tag (Trusted Publishing, `publish` job; a new package name still needs one hand publish first, then its Trusted Publisher entry). Open follow-ups: Lotsman pulls node-runtime tarballs for other OSes into its Flatpak sources (gjsify #2851).
Executor: `paid-sonnet` · Needs: D1 · Unblocks: P43, P26

**Goal.** `gi://Priel?version=0` resolves in every Lotsman artifact, not only the Flatpak. Priel
is built once per target, published as per-platform npm packages, and picked up by `gjsify ship`
for the deb, the rpm, the AppImage, the arm64 deb, both macOS zips and the Windows zip + MSI. The
work lands in `JumpLink/priel` (the binaries) and in `gjsify` (the one staging seam that is
missing), under their own `AGENTS.md` and gates.

**Read first:** `src/meson.build:83-162` and `meson.build:22-23` (what is built, and the floor),
`.github/workflows/ci.yml:36-96` (the five legs that already compile these targets), Lotsman's
`app/src/frontends/gui/priel.ts` and `app/package.json`'s `gjsify.ship`, Lotsman's
`.github/workflows/release.yml:145-211`, and in gjsify: `docs/adr/0017-native-package-distribution.md`,
`docs/prebuilds.md`, `packages/infra/cli/src/utils/ship/{launcher,layout,app-runtime,discover}.ts`.

## How

### 1. Six packages, built in Priel's own repo

| Package | Holds |
|---|---|
| `@atoll-os/priel` | the facade: `gjsify.platforms`, the platform packages as `optionalDependencies` (four until Q2 is picked up), no binary |
| `@atoll-os/priel-linux-x64` | `prebuilds/linux-x64/{libpriel-0.so.0, Priel-0.typelib}` |
| `@atoll-os/priel-linux-arm64` | `prebuilds/linux-arm64/…` |
| `@atoll-os/priel-darwin-arm64` | `prebuilds/darwin-arm64/{libpriel-0.0.dylib, Priel-0.typelib}` |
| `@atoll-os/priel-darwin-x64` | `prebuilds/darwin-x64/{libpriel-0.0.dylib, Priel-0.typelib}`, built against the pinned Intel closure (Q6, reversed) |
| `@atoll-os/priel-win32-x64` | `prebuilds/win32-x64/{libpriel-0.dll, Priel-0.typelib}` — **deferred (Q2)**, not built in this phase |

This is ADR 0017's split verbatim — facade keeps the declaration, siblings carry the bytes
(`docs/adr/0017-native-package-distribution.md:203-212`) — and the live precedent is the Dock-reopen
bridge: `@gjsify/quartz-bridge` + `…-darwin-arm64` (`utils/ship/app-runtime.ts:293-299`). The
scope is **not** `@gjsify/*`: gjsify's `scripts/check-shipped-runtime-packages.mjs:67-68`
enumerates only `packages/node-runtime/*` and `packages/node-gi/gtk-runtime-*`, so a Priel package
there would be a name that rule cannot see. Nothing in the consumer needs the scope anyway —
`detectNativePackages` walks every `@scope/name` under `node_modules`
(`utils/detect-native-packages.ts:359-372`).

**Host repo: `JumpLink/priel`.** The meson build and all five toolchains are already there
(`.github/workflows/ci.yml`), and a build in gjsify would have to fetch Priel's sources to reach
them. Manifests are **generated, never hand-written** — `gjsify.glibcRequires` and the npm `libc`
filter are measured from the ELF (`gjsify/docs/prebuilds.md:20`); port
`scripts/generate-platform-packages.mjs`'s shape rather than writing six manifests by hand.
Staging goes through `stage-prebuild.mjs`, not `cp`.

**Which leg builds what.** A new `prebuilds` job, separate from `gates`:

- **linux-x64 / linux-arm64** — a Fedora container on `ubuntu-latest` and `ubuntu-24.04-arm`, the
  pair and the reason in `gjsify/.github/workflows/prebuilds.yml:469-506`: the container is chosen
  for the **glibc floor**, and the existing `fedora:45` `gates` container is not that choice.
- **darwin-arm64** — `macos-15`; macOS 15 is gjsify's declared floor (ADR 0074), and a dylib
  built on `macos-latest` (macOS 26) would require macOS 26, so staging rejects any `minos` above
  15.0. Homebrew gtk4/libadwaita is
  the same source `@gjsify/gtk-runtime-darwin-*` takes its closure from (`ci.yml:51`), which is
  what makes the two link-compatible.
- **darwin-x64** — back since 2026-12-16 (Q6 reversed). Homebrew builds no Intel bottles for new
  versions, which is why the first Intel legs compiled from source (runs 48675613733, 48727745812).
  gjsify solved it: `.github/scripts/brew-install-gtk.sh` pins homebrew-core to `ea4f16ce44a0c4e6c62ab24cee53f71d55a52ff1`
  (2026-08-25, gtk4 4.22.4, libadwaita 1.9.3) and fails on any source build. Priel copies that script
  and uses it for both macOS arches; its Intel library is built against the same pin as
  `@gjsify/gtk-runtime-darwin-x64`, the GTK it is loaded into. Bump the pin together with gjsify's.
- **win32-x64** — deferred (Q2); when it is picked up, see § 3.

### 2. How the typelib finds its library

The GIR records the bare soname (`shared-library="libpriel-0.so.0"`, and `readelf -d` on the built
library confirms `SONAME libpriel-0.so.0`), so GI resolves the typelib and then `g_module_open`s
that leaf. Both halves must be answered, and the answer differs per OS:

- **Linux.** `bundledTypelibs` flattens into `dirs.native` = `lib/<binaryName>/gi`
  (`utils/ship/layout.ts:483`) and the launcher prepends that directory to **both**
  `GI_TYPELIB_PATH` and `LD_LIBRARY_PATH` (`utils/ship/launcher.ts:155-164`). Nothing to build.
- **macOS.** The `.app` launcher exports `GI_TYPELIB_PATH` and `GJSIFY_GI_LIBRARY_PATH` for
  `Contents/Resources/native` and must never export `DYLD_*` (`launcher.ts:328-343` and its
  numbered note at `:226-252`). The dylib is relocated to `@rpath/libpriel-0.0.dylib` with its
  gtk/adwaita refs rewritten to `@rpath/<leaf>`, `@loader_path` first — the one-GLib rule, tooling
  in `gjsify/scripts/relocate-macho.mjs`.
- **Windows.** No rpath: a DLL comes off `PATH`, off the loading image's directory, or not at all
  (`launcher.ts:386-393`). The launcher prepends `dirs.native` (= `lib`, `layout.ts:806`) to `PATH`
  when typelibs are staged (`launcher.ts:454`), but deliberately **not** the closure's `gtk/bin` —
  node-gi prepends that in-process before requiring the addon, and Windows re-reads the search path
  at every `LoadLibrary` (`launcher.ts:396-407`).

**Decision: Linux through `bundledTypelibs`, macOS and Windows into the carried closure.** On
darwin and win32 the GTK closure lives at `…/native/node-gi/prebuilds/<target>/gtk`, while
`bundledTypelibs` flattens into `native/` — so a libpriel staged flat would need
`@loader_path/node-gi/prebuilds/<target>/gtk/lib` baked into the image. The Quartz bridge already
solved this: its typelib goes into the closure's `girepository-1.0` and its library into the
closure's `lib`/`bin` (`app-runtime.ts:612-623`, `nativeSubdirOf` at `:682-684`), where node-gi
already has both on GI's typelib and library search paths and `@loader_path` alone resolves GTK.

**`priel.ts` needs no change.** `locatePriel` searches only a user prefix
(`priel.ts:209-227`), and that stays correct: `loadPriel` treats "not found in a user prefix" as
non-final and falls through to a plain `import('gi://Priel?version=0')` (`priel.ts:286-290`), which
is exactly what the launcher's `GI_TYPELIB_PATH` and node-gi's search paths serve. Adding an npm
candidate would be a second, diverging copy of a path the launcher already exports. Verify this by
measurement in the gate, not by reading.

### 3. Per payload

| Payload | Carries | Mechanism | gjsify change |
|---|---|---|---|
| deb x64 (`release.yml:145-147`) | `libpriel-0.so.0` + `Priel-0.typelib` in `/usr/lib/lotsman-app/gi` | `bundledTypelibs.linux-x64` gains `../node_modules/@atoll-os/priel-linux-x64/prebuilds/linux-x64` | none |
| rpm x64 | the same two files | the same list entry | none |
| AppImage x64 | the same two files | the same list entry — one payload, three packers | none |
| deb arm64 (`:154-159`) | the arm64 `.so` + typelib | `bundledTypelibs.linux-arm64`, after `gjsify install --cpu arm64` | none |
| macOS zip ×2 (`:190-202`) | `libpriel-0.0.dylib` + typelib **inside** the closure | a third slot beside `resolveQuartzBridge` | **yes** |
| Windows zip + MSI (`:206-211`) | nothing in this phase (Q2): ships without Priel; later `libpriel-0.dll` + typelib inside the closure | the same slot, later | not now |

The Linux rows need no gjsify work because `resolveBundledTypelibs` already takes `<os>-<arch>`
keys that add to their `<os>` key (`utils/ship/discover.ts:232-264` on `main`; the local
`feat/system-accounts-dav` checkout predates `layoutArch` — read the published one).

The gjsify change is **one generalisation, not a Priel special case**: `resolveQuartzBridge` is
hard-coded to `GjsifyQuartz-1.0.typelib` / `libgjsifyquartz.dylib` and to `darwin-`
(`app-runtime.ts:293-351`). Lift it to a declared list of "GI companions staged into the closure",
keyed per target, with the Quartz bridge as its first entry — werkstatt's fix-at-the-core rule,
and it makes the same mechanism available to Curlew in P26.

Nothing needs a `typelibPackages` row and no unmapped-namespace failure can occur: `priel.ts`
assembles the `gi://` specifier at run time precisely so the bundler does not list it
(`priel.ts:30-34`), so `gjsify ship` never sees `Priel` as a namespace. The staged filename also
removes it from `hostProvidedNamespaces` (`utils/ship/depends.ts:346-352`), which is what keeps the
AppImage's "takes these from your system" sentence honest.

### 4. The closure, and where the floor bites

`readelf -d` on the built library: `libgtk-4.so.1`, `libadwaita-1.so.0`, `libpango-1.0.so.0`,
`libgraphene-1.0.so.0`, `libgio/libgobject/libglib-2.0`, `libm`, `libc`. Nothing else — `libebb`
is a static library that is not installed (`behaviour/meson.build:11-29`), and haptics is Linux-only
with a no-op elsewhere (`behaviour/meson.build:7-9`), so feedbackd is not a new dependency.

The floor is `gtk4 >= 4.22`, `libadwaita-1 >= 1.9` (`meson.build:22-23`), and it is what decides
three rows:

- **deb.** `Depends:` must gain `libgtk-4-1 (>= 4.22)` and `libadwaita-1-0 (>= 1.9)` via
  `gjsify.ship.depends.deb`. Debian trixie ships GTK 4.18 / libadwaita 1.7, so **the deb then
  refuses to install there** — the same honest-floor trade `minNodeVersion` and `minGjsVersion`
  already make in this pipeline (gjsify `docs/adr/0024-…:139`, `types/config-data.ts`'s
  `minNodeVersion` note). Open question Q3.
- **arm64 deb.** VibeOS is Debian sid with GTK 4 and libadwaita (`dev/device.md:8`), above the
  floor. This row is safe.
- **rpm.** Fedora 45 is at 4.22; add the `rpm` spellings for symmetry.
- **AppImage.** Carries no GTK and can enforce nothing; the floor stays a runtime requirement, and
  the generated "takes these from your system" sentence is where a user sees it.
- **macOS.** The closure comes from Homebrew bottles, and Priel's floor comment names exactly that
  pair (`meson.build:20`: "Curlew's Intel macOS closure, gtk 4.22.4, libadwaita 1.9.3"). Safe, and
  measure it anyway — `pkg-config --modversion` is already in the macOS leg (`ci.yml:52-55`).
- **Windows — the one unresolved closure.** `@gjsify/gtk-runtime-win32-x64` is gvsbuild/MSVC, and
  Priel's sources need `g_autoptr`/the cleanup attribute, which is why its CI leg uses MSYS2 UCRT64
  gcc (`ci.yml:63-75`). The gvsbuild catalogue in gjsify (`packages/node-gi/scripts/gvsbuild-catalogue.json`,
  version 2026.6.0, read 2026-09-11) lists `libadwaita` with a patch but records no versions, so
  **whether that closure meets 4.22 / 1.9 at all is unmeasured — measure it first.**

  Then, for the compiler: **try `clang-cl` against the gvsbuild prefix.** clang implements
  `__attribute__((cleanup))`, which is what `g_autoptr` expands to, and emits MSVC-ABI objects that
  link gvsbuild's import libraries. If that measurement fails, **Windows ships without Priel** —
  not a workaround but the designed state: `priel.ts` exists to make the app whole without it
  (`priel.ts:4-7`, `main.ts:283`). Either outcome is written down; the fallback is not taken
  silently. Open question Q2.

### 5. Order

No commit crosses a submodule boundary, and every publish is Pascal's step
(`docs/plan/README.md:27`).

1. **priel** — the generated manifests, the `prebuilds` CI job, the five staging steps. Each leg
   ends in a **real load test** (`dlopen(RTLD_NOW)` plus one `gi://Priel` import under the target's
   own runtime); gjsify's rule, and the reason a typelib without its library is worse than none
   (`gjsify/docs/prebuilds.md:45`). Commit in the submodule.
2. **Pascal:** `gjsify onboard` for the names (no win32, Q2; `@atoll-os/priel-darwin-x64` is new and needs onboarding too), then the 0.0.2 publish. A new npm name needs
   onboarding before the release that ships it (`commands/onboard.ts:1-25`).
3. **gjsify** — the closure-companion seam from § 3, with its spec, committed and released in the
   gjsify submodule. Pascal publishes.
4. **lotsman** — `app/package.json` (`bundledTypelibs.linux-*`, the new companion declaration,
   `depends`), the five `gjsify install --os/--cpu` steps in `release.yml`, and the per-artifact
   asserts of § Gate. Commit in the submodule.
5. **werkstatt** — bump the priel, gjsify and lotsman pointers, last, in that order.

Append the ai-log row (`docs/plan/README.md:22`).

## Gate

Two halves per payload: the files are **in** the artifact, and the app **loaded** them.
`LOTSMAN_PRIEL_LOG=1` makes Lotsman print `lotsman: priel: present…` or `priel: absent (<reason>)`
at startup (`main.ts:280-281`, notes from `priel.ts:284-294`) — that line is the assertion, and
`absent` fails the gate.

```bash
# in the artifact — runs on the assembly host, for every payload
dpkg-deb -c  lotsman-app_${V}-1_amd64.deb | grep -E 'gi/(libpriel-0\.so\.0|Priel-0\.typelib)$'
dpkg-deb -c  lotsman-app_${V}-1_arm64.deb | grep -E 'gi/(libpriel-0\.so\.0|Priel-0\.typelib)$'
rpm -qlp     lotsman-app-${V}-1.x86_64.rpm | grep -E '/gi/(libpriel|Priel-0)'
./lotsman-app-${V}-1.x86_64.AppImage --appimage-extract >/dev/null && \
  ls squashfs-root/usr/lib/lotsman-app/gi/ | grep -E 'libpriel|Priel-0'
unzip -l Lotsman-darwin-arm64.zip | grep -E 'gtk/(lib/libpriel-0\.0\.dylib|girepository-1\.0/Priel-0\.typelib)'
# Windows (Q2): no Priel in this phase; the zip must NOT carry it, and the
# app must still start
! unzip -l Lotsman-win32-x64.zip  | grep -E 'libpriel|Priel-0\.typelib'
unzip -l Lotsman-darwin-x64.zip | grep -E 'gtk/(lib/libpriel-0\.0\.dylib|girepository-1\.0/Priel-0\.typelib)'

# loaded — on the OS that runs it (ADR 0024 § A1: assembly is not host-bound, verification is)
sudo apt install ./lotsman-app_${V}-1_amd64.deb
LOTSMAN_PRIEL_LOG=1 timeout 20 ~/Projekte/werkstatt/scripts/headless-run -- lotsman-app 2>&1 \
  | tee /dev/stderr | grep -q 'lotsman: priel: present'
```

- The same `headless-run` + grep for the rpm (Fedora) and the extracted AppImage.
- **arm64 deb:** on the phone, over the route in `dev/device.md` — no CI leg runs arm64 Debian.
- **macOS arm64:** on `macos-15`, `LOTSMAN_PRIEL_LOG=1 Lotsman.app/Contents/MacOS/lotsman-app`,
  same grep; headless is not available, so the run is windowed under a timeout.
- **macOS x64:** on `macos-15-intel`, the same run and the same grep as arm64, since Q6 was reversed.
- **Windows:** on `windows-latest`, `set LOTSMAN_PRIEL_LOG=1` then `lotsman-app.cmd`, same grep. Q2
  landed on "no Priel on Windows" for now, so this row asserts `priel: absent` **and** that the app starts
  and the composer works — the fallback is gated, not merely allowed.
- The report carries the measured gvsbuild gtk4/libadwaita versions and the clang-cl result, pass
  or fail, and names which payloads ship Priel and which do not.

## What needs Pascal

| | Question | Answer (Pascal, 2026-12-10) |
|---|---|---|
| **Q1** | npm scope: `@jumplink/priel-*`, or `@gjsify/priel-*`? Decides what `gjsify onboard` and the Trusted Publisher entries are created for, so it is cheap now and expensive after the first publish. | **`@atoll-os/priel-*`**, under a new `atoll-os` organisation on npm and GitHub (`@atoll` is taken on both). |
| **Q2** | Windows: accept `clang-cl` against the gvsbuild prefix as the route to try (and ship Windows without Priel if it fails the measurement), or skip Windows now and keep the MSYS2 leg as a test-only build? | **Skip Windows now**, retrofit later. Priel is optional at runtime (`priel.ts:4-7`), so the Windows payload ships without it under the gated fallback of § Gate (`priel: absent`, the app starts, the composer works); `@atoll-os/priel-win32-x64` is not built or published in this phase, and the MSYS2 leg stays a test-only build. |
| **Q3** | The deb's `Depends: libadwaita-1-0 (>= 1.9)` makes it uninstallable on Debian trixie and Ubuntu 24.04. Accept that floor, or build a second deb without Priel for those? | **Accept the floor**, one deb. |
| **Q4** | Five prebuild legs on every push to Priel, or a release-only workflow triggered by a tag? | **On a tag, plus `workflow_dispatch`.** |
| **Q5** | The publishes themselves: six new npm packages, then a gjsify release, then a Lotsman release. | **Approved**, in that order, each after its gate. |
| **Q6** | darwin-x64: Homebrew builds no Intel bottles for new versions, so the Intel leg compiled its closure from source (runs 48675613733, 48727745812). Defer it as Windows, build from source, or wait for gjsify's own Intel decision? | **Reversed 2026-12-16** (Pascal: he tests on Intel macOS in a VM). Deferred on 2026-12-11; picked up again with gjsify's solution: homebrew-core pinned to `ea4f16ce44a0c4e6c62ab24cee53f71d55a52ff1` (gtk4 4.22.4, libadwaita 1.9.3), bottles only, one script for both arches. `@atoll-os/priel-darwin-x64` ships at 0.0.2 with the other four. |
