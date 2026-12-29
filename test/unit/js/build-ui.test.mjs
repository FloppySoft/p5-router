import assert from 'node:assert/strict';
import test from 'node:test';
import {
  mergeExternalPresetEntries,
  validatePolicyPartitionCsv,
} from '../../../scripts/build-ui.mjs';

test('BU-01: validatePolicyPartitionCsv enforces policy row presence, validity, and 2x slot fit', () => {
  const valid = [
    '# Name, Type, SubType, Offset, Size',
    'factory, app, factory, 0x010000, 0x0F0000,',
    'policy,  data, 0x40,   0x100000, 0x020000,',
  ].join('\n');
  assert.equal(validatePolicyPartitionCsv(valid, 65536), 0x20000);
  assert.throws(() => validatePolicyPartitionCsv(valid, 65537), /exceeds policy partition size/);

  const missing = 'factory, app, factory, 0x010000, 0x0F0000,\n';
  assert.throws(() => validatePolicyPartitionCsv(missing, 65536), /missing valid `policy` partition row/);

  const badSize = 'policy, data, 0x40, 0x100000, notanumber,\n';
  assert.throws(() => validatePolicyPartitionCsv(badSize, 65536), /exceeds policy partition size/);
});

test('BU-02: mergeExternalPresetEntries deduplicates and truncates at count, pool, and slot boundaries', () => {
  // 1. maxDomains boundary + deduplication
  const p1 = { entries: ['a.example'] };
  const r1 = mergeExternalPresetEntries(p1, ['a.example', 'b.example', 'c.example', 'd.example'], {
    maxDomains: 3,
    maxDomainPool: 10000,
    slotSize: 65536,
  });
  assert.equal(r1.added, 2);
  assert.deepEqual(p1.entries, ['a.example', 'b.example', 'c.example']);

  // 2. maxDomainPool boundary ('a.example' = 1+9=10 B; 'b.example' = 10 B -> fits 20 B, 'c.example' overflows 25 B)
  const p2 = { entries: ['a.example'] };
  const r2 = mergeExternalPresetEntries(p2, ['b.example', 'c.example'], {
    maxDomains: 100,
    maxDomainPool: 25,
    slotSize: 65536,
  });
  assert.equal(r2.added, 1);
  assert.equal(r2.poolBytes, 20);
  assert.deepEqual(p2.entries, ['a.example', 'b.example']);

  // 3. total compiled slotSize boundary (header=40 B; 'a.t' -> idx=4 + blob=4 => 48 B; 'b.t' -> +8=56 B; 'c.t' -> +8=64 > 60)
  const p3 = { entries: ['a.t'] };
  const r3 = mergeExternalPresetEntries(p3, ['b.t', 'c.t'], {
    maxDomains: 100,
    maxDomainPool: 1000,
    slotSize: 60,
  });
  assert.equal(r3.added, 1);
  assert.equal(r3.estBytes, 56);
  assert.deepEqual(p3.entries, ['a.t', 'b.t']);
});
