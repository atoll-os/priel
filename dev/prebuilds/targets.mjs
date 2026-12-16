// SPDX-FileCopyrightText: 2026 Pascal Garber
// SPDX-License-Identifier: MIT
//
// The one definition of what P100 publishes: the facade, the platform targets and the manifest each
// package gets. generate-platform-packages.mjs writes and checks them, stage-prebuild.mjs fills them.

import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

export const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '../..');
export const SCOPE = '@atoll-os';
export const FACADE = `${SCOPE}/priel`;
export const TYPELIB = 'Priel-0.typelib';
const REPO = 'https://github.com/atoll-os/priel';
const LICENSE = 'LGPL-2.1-or-later';

// Windows (win32-x64) is deferred, P100 Q2: no entry here means no package, no job, no dependency.
export const TARGETS = [
  { target: 'linux-x64', os: 'linux', cpu: 'x64', library: 'libpriel-0.so.0' },
  { target: 'linux-arm64', os: 'linux', cpu: 'arm64', library: 'libpriel-0.so.0' },
  { target: 'darwin-arm64', os: 'darwin', cpu: 'arm64', library: 'libpriel-0.0.dylib' },
  { target: 'darwin-x64', os: 'darwin', cpu: 'x64', library: 'libpriel-0.0.dylib' },
];

/** The version is meson.build's, nobody types it twice. */
export function readVersion() {
  const text = readFileSync(resolve(ROOT, 'meson.build'), 'utf8');
  const match = /project\([^)]*?version:\s*'([^']+)'/s.exec(text);
  if (!match) throw new Error('no version in meson.build');
  return match[1];
}

export const platformName = (target) => `${FACADE}-${target}`;
export const platformDir = (target) => `npm/priel-${target}`;

const common = (dir) => ({
  license: LICENSE,
  repository: { type: 'git', url: `git+${REPO}.git`, directory: dir },
  bugs: { url: `${REPO}/issues` },
  homepage: `${REPO}#readme`,
  publishConfig: { access: 'public' },
});

/** @param {{glibcRequires?: string|null}} measured read from the built ELF by stage-prebuild.mjs */
export function platformManifest(version, t, measured = {}) {
  const gjsify = { platforms: [t.target], prebuilds: 'prebuilds' };
  if (measured.glibcRequires) gjsify.glibcRequires = { [t.target]: measured.glibcRequires };
  return {
    name: platformName(t.target),
    version,
    description:
      `${t.target} prebuilt libpriel and GObject-Introspection typelib for ${FACADE}. ` +
      `Installed automatically on ${t.os}/${t.cpu} as an optionalDependency of that package ` +
      'and skipped everywhere else. Contains no JavaScript.',
    os: [t.os],
    cpu: [t.cpu],
    files: ['prebuilds', 'LICENSE'],
    gjsify,
    ...common(platformDir(t.target)),
  };
}

export function facadeManifest(version) {
  return {
    name: FACADE,
    version,
    description:
      'Priel, touch-first Adwaita widgets for GTK 4: the native library and typelib as per-platform ' +
      'packages. Contains no binary itself and no JavaScript.',
    files: ['README.md', 'LICENSE'],
    gjsify: { platforms: TARGETS.map((t) => t.target) },
    optionalDependencies: Object.fromEntries(TARGETS.map((t) => [platformName(t.target), version])),
    ...common('npm/priel'),
  };
}

export function platformReadme(version, t) {
  return [
    `# ${platformName(t.target)}`,
    '',
    `The ${t.target} build of [Priel](${REPO}) ${version}: \`${t.library}\` and \`${TYPELIB}\`, staged in`,
    `\`prebuilds/${t.target}/\`. Install \`${FACADE}\` instead; this package is its optional`,
    'dependency for one platform.',
    '',
    'It needs GTK >= 4.22 and libadwaita >= 1.9 at run time and does not carry them.',
    `License: ${LICENSE}.`,
    '',
  ].join('\n');
}

export function facadeReadme(version) {
  return [
    `# ${FACADE}`,
    '',
    `[Priel](${REPO}) ${version} for GJS apps, as native packages per platform:`,
    TARGETS.map((t) => `\`${platformName(t.target)}\``).join(', ') + '.',
    'The package manager installs the one that fits.',
    '',
    `License: ${LICENSE}.`,
    '',
  ].join('\n');
}

export const json = (obj) => `${JSON.stringify(obj, null, 2)}\n`;

/** Every generated file of the committed set: relative path to content. */
export function generatedFiles(version) {
  const files = {
    'npm/priel/package.json': json(facadeManifest(version)),
    'npm/priel/README.md': facadeReadme(version),
  };
  for (const t of TARGETS) {
    files[`${platformDir(t.target)}/package.json`] = json(platformManifest(version, t));
    files[`${platformDir(t.target)}/README.md`] = platformReadme(version, t);
  }
  return files;
}
