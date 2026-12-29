#!/usr/bin/env node
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { gzipSync } from 'node:zlib';
import { loadProfileMeta, renderUiHtml, resolveProfilePolicySettings } from './ui-profile-helper.mjs';

const MAX_GZIP_BYTES = 96 * 1024; // 96 KiB budget (room for fetched external lists)
const MAX_EXTERNAL_ENTRIES_PER_PRESET = 4000; // Capped further by active profile maxDomains

const SKIP_HOSTS = new Set([
  'localhost',
  'localhost.localdomain',
  'local',
  'broadcasthost',
  'ip6-localhost',
  'ip6-loopback',
  '0.0.0.0',
]);

function validDomain(d) {
  if (!d || d.length > 253) return false;
  return d.split('.').every((l) => l && l.length <= 63 && /^[a-z0-9_-]+$/.test(l));
}

function parseExternalDomains(text) {
  const out = [];
  for (const rawLine of text.split(/\r?\n/)) {
    let line = rawLine.trim();
    if (!line || line.startsWith('!') || line.startsWith('#')) continue;
    line = line.replace(/#.*$/, '').trim();
    if (!line) continue;
    const hosts = line.match(/^(?:0\.0\.0\.0|127\.0\.0\.1)\s+(\S+)$/);
    if (hosts) line = hosts[1];
    const abp = line.match(/^\|\|([a-zA-Z0-9._-]+)\^?$/);
    if (abp) line = abp[1];
    const dnsmasq = line.match(/^address=\/([^/]+)\//);
    if (dnsmasq) line = dnsmasq[1];
    line = line.toLowerCase().replace(/\.$/, '');
    if (validDomain(line) && line.includes('.') && !SKIP_HOSTS.has(line)) {
      out.push(line);
    }
  }
  return out;
}

export function validatePolicyPartitionCsv(csvText, slotSize) {
  let foundPolicyRow = false;
  for (const raw of String(csvText).split(/\r?\n/)) {
    const line = raw.trim();
    if (!line || line.startsWith('#')) continue;
    const cols = line.split(',').map((c) => c.trim());
    if (cols.length >= 5 && cols[0] === 'policy') {
      foundPolicyRow = true;
      const partSize = Number(cols[4]);
      if (!Number.isFinite(partSize) || partSize <= 0 || slotSize * 2 > partSize) {
        throw new Error(
          `2 x policySlotSize (${slotSize * 2} B) exceeds policy partition size (${partSize} B) in partitions.csv`
        );
      }
      return partSize;
    }
  }
  if (!foundPolicyRow) {
    throw new Error('missing valid `policy` partition row in partitions.csv');
  }
}

export function mergeExternalPresetEntries(
  preset,
  extras,
  { maxDomains, maxDomainPool, slotSize, maxPerPreset = MAX_EXTERNAL_ENTRIES_PER_PRESET }
) {
  const seen = new Set(preset.entries || []);
  const maxAdd = Math.max(0, Math.min(maxPerPreset, maxDomains - seen.size));
  let poolBytes = [...seen].reduce((sum, d) => sum + 1 + d.length, 0);
  // Reserve header (40 B) + 4-byte offset index + length-prefixed domain blob within slotSize
  let estBytes = 40 + seen.size * 4 + poolBytes;
  let added = 0;
  for (const d of extras) {
    if (seen.has(d)) continue;
    if (added >= maxAdd) break;
    const entryPool = 1 + d.length;
    if (poolBytes + entryPool > maxDomainPool) break;
    if (estBytes + 4 + entryPool > slotSize) break;
    seen.add(d);
    preset.entries.push(d);
    poolBytes += entryPool;
    estBytes += 4 + entryPool;
    added++;
  }
  return { added, poolBytes, estBytes };
}

function runBuildUi() {
  const root = process.cwd();
  const { paths, uiMeta, presets } = loadProfileMeta(root);
  const profileName = paths.profileName;

  const policySettings = resolveProfilePolicySettings(uiMeta);

  // Cross-check ui_meta.json policyMagic / policySlotSize against profile_config.h and partitions.csv
  const profileCfgPath = resolve(paths.profileDir, 'profile_config.h');
  if (existsSync(profileCfgPath)) {
    const cfgText = readFileSync(profileCfgPath, 'utf8');
    if (uiMeta.policyMagic !== undefined && uiMeta.policyMagic !== null) {
      const m = cfgText.match(/#define\s+PROFILE_POLICY_MAGIC\s+(0x[0-9a-fA-F]+|\d+)u?/);
      if (m) {
        const hdrMagic = Number(m[1]) >>> 0;
        if (hdrMagic !== policySettings.magic) {
          console.error(
            `[build-ui] FAIL: policyMagic mismatch in profile "${profileName}": ui_meta.json=0x${policySettings.magic.toString(16)} vs profile_config.h=0x${hdrMagic.toString(16)}`
          );
          process.exit(1);
        }
      }
    }
    const sm = cfgText.match(/#define\s+PROFILE_POLICY_SLOT_SIZE\s+(0x[0-9a-fA-F]+|\d+)u?/);
    if (sm) {
      const hdrSlot = Number(sm[1]);
      if (hdrSlot !== policySettings.slotSize) {
        console.error(
          `[build-ui] FAIL: policySlotSize mismatch in profile "${profileName}": ui_meta.json=${policySettings.slotSize} vs profile_config.h=${hdrSlot}`
        );
        process.exit(1);
      }
    }
  }

  const partCsvPath = resolve(root, 'partitions.csv');
  if (existsSync(partCsvPath)) {
    try {
      validatePolicyPartitionCsv(readFileSync(partCsvPath, 'utf8'), policySettings.slotSize);
    } catch (err) {
      console.error(`[build-ui] FAIL: ${err.message}`);
      process.exit(1);
    }
  }

  // Merge optional external lists fetched by `npm run fetch:lists` (gitignored)
  const extDir = resolve(root, 'policy/assets/external');
  let mergedExtCount = 0;
  for (const section of ['block', 'allow']) {
    for (const preset of presets[section] || []) {
      if (!preset.externalFile) continue;
      const extPath = resolve(extDir, preset.externalFile);
      delete preset.externalFile;
      if (!existsSync(extPath)) continue;
      const extras = parseExternalDomains(readFileSync(extPath, 'utf8'));
      const { added } = mergeExternalPresetEntries(preset, extras, policySettings);
      if (added > 0) {
        mergedExtCount += added;
        console.log(`[build-ui] Merged ${added} external domain(s) into preset "${preset.id}"`);
      }
    }
  }

  const html = readFileSync(resolve(root, 'web/index.html'), 'utf8');
  const css = readFileSync(resolve(root, 'web/style.css'), 'utf8');
  const js = readFileSync(resolve(root, 'web/app.js'), 'utf8');
  const bundled = renderUiHtml({ html, css, js, uiMeta, presets, minifyCss: true });

  const gz = gzipSync(Buffer.from(bundled, 'utf8'), { level: 9 });
  console.log(
    `[build-ui] Profile: ${profileName} | External domains merged: ${mergedExtCount} | Raw: ${Buffer.byteLength(bundled)} B | Gzip: ${gz.length} B / ${MAX_GZIP_BYTES} B budget`
  );

  if (gz.length > MAX_GZIP_BYTES) {
    console.error(`[build-ui] FAIL: gzipped UI exceeds ${MAX_GZIP_BYTES} B budget.`);
    process.exit(1);
  }

  const lines = [];
  for (let i = 0; i < gz.length; i += 16) {
    lines.push(
      '    ' +
        [...gz.subarray(i, i + 16)].map((b) => `0x${b.toString(16).padStart(2, '0')}`).join(', ') +
        ','
    );
  }

  const header = `#ifndef GENERATED_UI_ASSETS_H
#define GENERATED_UI_ASSETS_H

#include <stddef.h>
#include <stdint.h>

static const uint8_t UI_INDEX_HTML_GZ[] = {
${lines.join('\n')}
};

static const size_t UI_INDEX_HTML_GZ_LEN = sizeof(UI_INDEX_HTML_GZ);

#endif /* GENERATED_UI_ASSETS_H */
`;

  const outPath = resolve(root, 'generated/ui_assets.h');
  mkdirSync(dirname(outPath), { recursive: true });
  writeFileSync(outPath, header);
  console.log(`[build-ui] Wrote ${outPath}`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  runBuildUi();
}
