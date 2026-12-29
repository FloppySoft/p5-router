#!/usr/bin/env node
/**
 * Fetches external community blocklists (including GPLv3-licensed lists) into
 * the gitignored `policy/assets/external/` directory so they are never tracked
 * or redistributed verbatim inside this MITNC-1.1-licensed repository.
 *
 * Run explicitly: `npm run fetch:lists`
 * Builds continue to work offline using the built-in curated presets in
 * `profiles/airtrap/presets.json` when external files are absent.
 */
import { mkdirSync, writeFileSync } from 'node:fs';
import { resolve } from 'node:path';

const OUT_DIR = resolve(process.cwd(), 'policy/assets/external');

const SOURCES = [
  {
    file: 'magicstuffcl-ps4-ps5-adguard.txt',
    license: 'GPL-3.0',
    url: 'https://raw.githubusercontent.com/MagicStuffCL/DnsblockListPS4PS5_Adguardhome/main/Ps4_PS5_dns.txt',
    desc: 'PlayStation PS4/PS5 AdGuard list',
  },
  {
    file: 'hagezi-native-lgwebos.txt',
    license: 'GPL-3.0',
    url: 'https://raw.githubusercontent.com/hagezi/dns-blocklists/main/wildcard/native.lgwebos-onlydomains.txt',
    desc: 'HaGeZi LG webOS native trackers',
  },
  {
    file: 'hagezi-native-samsung.txt',
    license: 'GPL-3.0',
    url: 'https://raw.githubusercontent.com/hagezi/dns-blocklists/main/wildcard/native.samsung-onlydomains.txt',
    desc: 'HaGeZi Samsung Smart TV native trackers',
  },
  {
    file: 'hagezi-native-roku.txt',
    license: 'GPL-3.0',
    url: 'https://raw.githubusercontent.com/hagezi/dns-blocklists/main/wildcard/native.roku-onlydomains.txt',
    desc: 'HaGeZi Roku native trackers',
  },
  {
    file: 'okazakee-tv-blocklist.txt',
    license: 'see upstream repo',
    url: 'https://raw.githubusercontent.com/Okazakee/tv-dns-blocklist/main/blocklist.txt',
    desc: 'Multi-platform Smart TV telemetry/ad blocklist (Sony/LG/Google/Samsung)',
  },
  {
    file: 'furkan-bayrak-lg-safe.txt',
    license: 'see upstream repo',
    url: 'https://raw.githubusercontent.com/furkan-bayrak/lg-tv-blocklist/main/lists/safe-domains.txt',
    desc: 'LG webOS safe telemetry & ad list',
  },
  {
    file: 'hkamran80-smart-tv.txt',
    license: 'see upstream repo',
    url: 'https://raw.githubusercontent.com/hkamran80/blocklists/main/smart-tv.txt',
    desc: 'Multi-vendor Smart TV list (Sony Bravia, LG, Panasonic, Fire TV)',
  },
  {
    file: 'peter-lowe-adservers.txt',
    license: 'free to use with attribution',
    url: 'https://pgl.yoyo.org/adservers/serverlist.php?hostformat=hosts&showintro=0&mimetype=plaintext',
    desc: 'Peter Lowe AdServer & Tracker list (~3.5k domains, low breakage)',
  },
  {
    file: 'adaway-hosts.txt',
    license: 'CC BY 3.0',
    url: 'https://adaway.org/hosts.txt',
    desc: 'AdAway default mobile ad & telemetry hosts list (~3k-7k domains)',
  },
];

async function main() {
  mkdirSync(OUT_DIR, { recursive: true });
  let ok = 0;
  let failed = 0;

  for (const src of SOURCES) {
    process.stdout.write(`[fetch-lists] ${src.file} (${src.license}) ... `);
    try {
      const res = await fetch(src.url, { signal: AbortSignal.timeout(15000) });
      if (!res.ok) {
        throw new Error(`HTTP ${res.status}`);
      }
      const text = await res.text();
      const dest = resolve(OUT_DIR, src.file);
      writeFileSync(dest, text, 'utf8');
      const lines = text.split(/\r?\n/).filter((l) => l.trim() && !l.trim().startsWith('#') && !l.trim().startsWith('!')).length;
      console.log(`OK (${lines} lines, ${Buffer.byteLength(text)} B)`);
      ok++;
    } catch (err) {
      console.log(`SKIP (${err.message})`);
      failed++;
    }
  }

  console.log(`[fetch-lists] Done: ${ok} fetched, ${failed} skipped -> ${OUT_DIR}`);
  if (ok === 0 && failed > 0) {
    process.exitCode = 1;
  }
}

main();
