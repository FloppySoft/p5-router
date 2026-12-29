import assert from 'node:assert/strict';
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
