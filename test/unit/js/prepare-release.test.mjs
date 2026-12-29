import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import test from 'node:test';
import { TARGETS, buildManifest, parsePartitionOffsets } from '../../../scripts/prepare-release.mjs';

test('PR-01: parsePartitionOffsets parses hex offsets and skips comments/blank lines', () => {
  const csv = [
    '# Name,   Type, SubType, Offset,   Size',
    '',
    'nvs,      data, nvs,     0x9000,   0x5000',
    '  factory, app, factory, 0x10000,  0x120000  ',
    '# trailing comment',
    'policy,   data, 0x40,    0x130000, 0x100000',
  ].join('\n');

  assert.deepEqual(parsePartitionOffsets(csv), {
    nvs: 0x9000,
    factory: 0x10000,
    policy: 0x130000,
  });
});

test('PR-02: buildManifest emits multi-chip offsets, shared policy, and prompt-erase flag', () => {
  const manifest = buildManifest({
    name: 'airtrap router',
    version: '0.2.0',
    targets: TARGETS,
    factoryOffset: 0x10000,
    policyOffset: 0x130000,
  });

  assert.equal(manifest.name, 'airtrap router');
  assert.equal(manifest.version, '0.2.0');
  assert.equal(manifest.new_install_prompt_erase, true);
  assert.deepEqual(
    manifest.builds.map((b) => b.chipFamily),
    ['ESP32-C3', 'ESP32-C6', 'ESP32-S3']
  );

  for (const [i, target] of TARGETS.entries()) {
    const build = manifest.builds[i];
    assert.deepEqual(build.parts, [
      { path: `firmware/${target.env}/bootloader.bin`, offset: 0x0 },
      { path: `firmware/${target.env}/partitions.bin`, offset: 0x8000 },
      { path: `firmware/${target.env}/firmware.bin`, offset: 0x10000 },
      { path: 'firmware/policy.bin', offset: 0x130000 },
    ]);
  }
});

test('PR-03: real partitions.csv offsets match generated manifest wiring', () => {
  const csv = readFileSync(resolve(process.cwd(), 'partitions.csv'), 'utf8');
  const offsets = parsePartitionOffsets(csv);
  assert.ok(Number.isFinite(offsets.factory), 'factory offset missing in partitions.csv');
  assert.ok(Number.isFinite(offsets.policy), 'policy offset missing in partitions.csv');
  assert.ok(Number.isFinite(offsets.ext_data), 'ext_data offset missing in partitions.csv');
  assert.ok(offsets.policy > offsets.factory, 'policy must come after factory');
  assert.ok(offsets.ext_data > offsets.policy, 'ext_data must come after policy');

  const manifest = buildManifest({
    name: 'test',
    version: '0.1.0',
    targets: [TARGETS[0]],
    factoryOffset: offsets.factory,
    policyOffset: offsets.policy,
  });
  assert.equal(manifest.builds[0].parts[2].offset, offsets.factory);
  assert.equal(manifest.builds[0].parts[3].offset, offsets.policy);
});
