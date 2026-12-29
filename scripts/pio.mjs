#!/usr/bin/env node
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { homedir } from 'node:os';
import { join } from 'node:path';

const candidates = [
  process.env.PIO_BIN,
  join(homedir(), '.platformio', 'penv', 'bin', 'pio'),
  'pio',
].filter(Boolean);

const pioBin = candidates.find((candidate) => candidate === 'pio' || existsSync(candidate));

if (!pioBin) {
  console.error('PlatformIO CLI not found. Set PIO_BIN or install PlatformIO.');
  process.exit(1);
}

const args = process.argv.slice(2);
const result = spawnSync(pioBin, args, {
  stdio: 'inherit',
  env: process.env,
});

if (result.error) {
  console.error(`Failed to execute ${pioBin}: ${result.error.message}`);
  process.exit(1);
}

process.exit(result.status ?? 1);
