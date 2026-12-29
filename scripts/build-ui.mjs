#!/usr/bin/env node
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { gzipSync } from 'node:zlib';
import { loadProfileMeta, renderUiHtml } from './ui-profile-helper.mjs';

const MAX_GZIP_BYTES = 96 * 1024; // 96 KiB budget (room for fetched Peter Lowe / AdAway lists)
const MAX_EXTERNAL_ENTRIES_PER_PRESET = 4000; // Fits comfortably in 512 KiB Policy v2 slot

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

const root = process.cwd();
const { paths, uiMeta, presets } = loadProfileMeta(root);
const profileName = paths.profileName;

// Cross-check ui_meta.json policyMagic against profile_config.h when both are present
const profileCfgPath = resolve(paths.profileDir, 'profile_config.h');
if (uiMeta.policyMagic !== undefined && uiMeta.policyMagic !== null && existsSync(profileCfgPath)) {
  const cfgText = readFileSync(profileCfgPath, 'utf8');
  const m = cfgText.match(/#define\s+PROFILE_POLICY_MAGIC\s+(0x[0-9a-fA-F]+|\d+)u?/);
  if (m) {
    const hdrMagic = Number(m[1]) >>> 0;
    const jsonMagic = Number(uiMeta.policyMagic) >>> 0;
    if (hdrMagic !== jsonMagic) {
      console.error(
        `[build-ui] FAIL: policyMagic mismatch in profile "${profileName}": ui_meta.json=0x${jsonMagic.toString(16)} vs profile_config.h=0x${hdrMagic.toString(16)}`
      );
      process.exit(1);
    }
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
    const seen = new Set(preset.entries || []);
    const extras = parseExternalDomains(readFileSync(extPath, 'utf8'));
    let added = 0;
    for (const d of extras) {
      if (seen.has(d)) continue;
      if (added >= MAX_EXTERNAL_ENTRIES_PER_PRESET) break;
      seen.add(d);
      preset.entries.push(d);
      added++;
    }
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
