#!/usr/bin/env node
import { spawnSync } from 'node:child_process';
import { readdirSync } from 'node:fs';
import { join } from 'node:path';

function collect(dir) {
  const out = [];
  for (const entry of readdirSync(dir, { withFileTypes: true })) {
    const p = join(dir, entry.name);
    if (entry.isDirectory()) out.push(...collect(p));
    else if (entry.name.endsWith('.mjs') || entry.name.endsWith('.js')) out.push(p);
  }
  return out;
}

const files = [...collect('scripts'), ...collect('web'), ...collect('test/e2e')];
let failed = false;
for (const file of files) {
  const res = spawnSync(process.execPath, ['--check', file], { stdio: 'inherit' });
  if (res.status !== 0) failed = true;
}
if (failed) process.exit(1);
console.log(`[check-js] Syntax OK (${files.length} files)`);
