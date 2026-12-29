#!/usr/bin/env node
/**
 * Fetches the Sony/PlayStation external blocklist into the gitignored
 * `policy/assets/external/` directory. Non-Sony lists are intentionally
 * omitted on p5-router to save flash memory and UI bundle size.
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
];

async function main() {
  mkdirSync(OUT_DIR, { recursive: true });
  let ok = 0;
  let failed = 0;

  for (const src of SOURCES) {
    process.stdout.write(`[fetch-lists] ${src.file} (${src.license}) ... `);
    try {
      const res = await fetch(src.url, { signal: AbortSignal.timeout(15000) });
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const text = await res.text();
      if (text.trim().length < 20) throw new Error('response too short');
      writeFileSync(resolve(OUT_DIR, src.file), text, 'utf8');
      console.log(`OK (${text.length} B)`);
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

main().catch((err) => {
  console.error('[fetch-lists] Fatal:', err);
  process.exit(1);
});
