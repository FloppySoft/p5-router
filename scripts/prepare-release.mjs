#!/usr/bin/env node
/**
 * Collects all built ESP32 target binaries (esp32c3, esp32c6, esp32s3, ...),
 * parses `partitions.csv` for exact flash offsets, builds merged single-file
 * flash images via PlatformIO's esptool.py, generates a unified multi-chip
 * `manifest.json` for ESP Web Tools, and writes `SHA256SUMS.txt`.
 */
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFileSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

export const TARGETS = [
  { env: 'esp32c3', chipFamily: 'ESP32-C3', bootOffset: 0x0, flashMode: 'qio' },
  { env: 'esp32c6', chipFamily: 'ESP32-C6', bootOffset: 0x0, flashMode: 'dio' },
  { env: 'esp32s3', chipFamily: 'ESP32-S3', bootOffset: 0x0, flashMode: 'dio' },
];

export function parsePartitionOffsets(csvText) {
  const offsets = {};
  for (const raw of String(csvText).split(/\r?\n/)) {
    const line = raw.trim();
    if (!line || line.startsWith('#')) continue;
    const cols = line.split(',').map((c) => c.trim());
    if (cols.length >= 4 && cols[0] && cols[3]) {
      offsets[cols[0]] = Number(cols[3]);
    }
  }
  return offsets;
}

export function buildManifest({ name, version, targets, factoryOffset, policyOffset }) {
  return {
    name,
    version,
    // Show ESP Web Tools' "Erase device" prompt so users can choose whether to
    // wipe or keep settings (when false/omitted, fresh installs erase automatically
    // without showing the checkbox).
    new_install_prompt_erase: true,
    builds: targets.map((t) => ({
      chipFamily: t.chipFamily,
      parts: [
        { path: `firmware/${t.env}/bootloader.bin`, offset: t.bootOffset },
        { path: `firmware/${t.env}/partitions.bin`, offset: 0x8000 },
        { path: `firmware/${t.env}/firmware.bin`, offset: factoryOffset },
        { path: 'firmware/policy.bin', offset: policyOffset },
      ],
    })),
  };
}

function runPrepareRelease() {
  const root = process.cwd();
  const profileName = process.env.AIRTRAP_PROFILE || 'airtrap';
  const pkg = JSON.parse(readFileSync(resolve(root, 'package.json'), 'utf8'));
  const rawTag = (process.env.RELEASE_TAG || process.env.GITHUB_REF_NAME || '').trim();
  const version = rawTag.replace(/^v/, '') || pkg.version || '0.1.0';
  const distDir = resolve(root, 'dist');
  const siteDir = resolve(root, '_site');
  const siteFwRoot = resolve(siteDir, 'firmware');

  const partOffsets = parsePartitionOffsets(readFileSync(resolve(root, 'partitions.csv'), 'utf8'));
  const factoryOffset = partOffsets.factory ?? 0x10000;
  const policyOffset = partOffsets.policy;
  if (!Number.isFinite(policyOffset)) {
    throw new Error('Could not find `policy` partition offset in partitions.csv');
  }

  const policyPath = resolve(root, 'generated/policy.bin');
  if (!existsSync(policyPath)) {
    throw new Error(`Missing required policy artifact: ${policyPath} (run \`npm run build:policy\` first)`);
  }

  const builtTargets = TARGETS.filter((t) =>
    existsSync(resolve(root, '.pio/build', t.env, 'firmware.bin')) &&
    existsSync(resolve(root, '.pio/build', t.env, 'bootloader.bin')) &&
    existsSync(resolve(root, '.pio/build', t.env, 'partitions.bin'))
  );
  if (builtTargets.length === 0) {
    throw new Error('No built ESP32 targets found in .pio/build/. Run `npm run build` first.');
  }

  rmSync(distDir, { recursive: true, force: true });
  rmSync(siteDir, { recursive: true, force: true });
  mkdirSync(distDir, { recursive: true });
  mkdirSync(siteFwRoot, { recursive: true });

  const sharedPolicyDist = resolve(distDir, 'policy.bin');
  copyFileSync(policyPath, sharedPolicyDist);
  copyFileSync(policyPath, resolve(siteFwRoot, 'policy.bin'));

  for (const t of builtTargets) {
    const pioDir = resolve(root, '.pio/build', t.env);
    const targetSiteDir = resolve(siteFwRoot, t.env);
    mkdirSync(targetSiteDir, { recursive: true });

    const bootSrc = resolve(pioDir, 'bootloader.bin');
    const partSrc = resolve(pioDir, 'partitions.bin');
    const appSrc = resolve(pioDir, 'firmware.bin');

    copyFileSync(bootSrc, resolve(targetSiteDir, 'bootloader.bin'));
    copyFileSync(partSrc, resolve(targetSiteDir, 'partitions.bin'));
    copyFileSync(appSrc, resolve(targetSiteDir, 'firmware.bin'));

    // Build single merged full-flash image for CLI / offline flashing
    const fullName = `${profileName}-v${version}-${t.env}-full.bin`;
    const fullPath = resolve(distDir, fullName);
    const mergeArgs = [
      'scripts/pio.mjs',
      'pkg',
      'exec',
      '-p',
      'tool-esptoolpy',
      '--',
      'esptool.py',
      '--chip',
      t.env,
      'merge_bin',
      '-o',
      fullPath,
      '--flash_mode',
      t.flashMode,
      '--flash_size',
      '4MB',
      `0x${t.bootOffset.toString(16)}`,
      bootSrc,
      '0x8000',
      partSrc,
      `0x${factoryOffset.toString(16)}`,
      appSrc,
      `0x${policyOffset.toString(16)}`,
      policyPath,
    ];
    const mergeRes = spawnSync(process.execPath, mergeArgs, { stdio: 'inherit', env: process.env });
    if (mergeRes.status !== 0) {
      throw new Error(`esptool.py merge_bin failed for ${t.env} (exit ${mergeRes.status ?? 'unknown'})`);
    }

    // Keep backwards-compatible flat files for primary esp32c3 release assets
    if (t.env === 'esp32c3') {
      copyFileSync(bootSrc, resolve(distDir, 'bootloader.bin'));
      copyFileSync(partSrc, resolve(distDir, 'partitions.bin'));
      copyFileSync(appSrc, resolve(distDir, 'firmware.bin'));
    }
  }

  // Load optional UI metadata title for manifest
  let manifestName = `${profileName} router`;
  const uiMetaPath = resolve(root, 'profiles', profileName, 'ui_meta.json');
  if (existsSync(uiMetaPath)) {
    const meta = JSON.parse(readFileSync(uiMetaPath, 'utf8'));
    if (meta.title) manifestName = meta.title;
  }

  const manifest = buildManifest({
    name: manifestName,
    version,
    targets: builtTargets,
    factoryOffset,
    policyOffset,
  });
  const manifestJson = JSON.stringify(manifest, null, 2) + '\n';
  writeFileSync(resolve(distDir, 'manifest.json'), manifestJson, 'utf8');
  writeFileSync(resolve(siteDir, 'manifest.json'), manifestJson, 'utf8');

  const siteIndexSrc = resolve(root, 'site/index.html');
  if (!existsSync(siteIndexSrc)) {
    throw new Error(`Missing required flasher page: ${siteIndexSrc}`);
  }
  copyFileSync(siteIndexSrc, resolve(siteDir, 'index.html'));

  const distFiles = readdirSync(distDir)
    .filter((f) => f !== 'SHA256SUMS.txt')
    .sort();
  const sumLines = distFiles.map((f) => {
    const digest = createHash('sha256').update(readFileSync(resolve(distDir, f))).digest('hex');
    return `${digest}  ${f}`;
  });
  writeFileSync(resolve(distDir, 'SHA256SUMS.txt'), sumLines.join('\n') + '\n', 'utf8');

  console.log(
    `[prepare-release] Ready: ${manifestName} v${version} | targets=${builtTargets.map((t) => t.env).join(',')} | ` +
      `policy@0x${policyOffset.toString(16)} | ${distFiles.length} dist files -> ${distDir} & ${siteDir}`
  );
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  runPrepareRelease();
}
