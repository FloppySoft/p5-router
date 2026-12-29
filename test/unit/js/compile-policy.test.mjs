import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import test from 'node:test';
import { loadProfileMeta, resolveProfilePolicySettings } from '../../../scripts/ui-profile-helper.mjs';
import {
  compilePolicy,
  crc32,
  normalizeDomain,
  parseCidr,
  parseIpv4,
  reverseLabels,
} from '../../../scripts/compile-policy.mjs';
import {
  decodePolicyBinaryV2,
  validatePolicyMagic,
  validatePolicySlotSize,
} from '../../../scripts/policy-codec.mjs';

test('CP-01: CRC32 known vector, IP/CIDR boundaries, and domain normalization', () => {
  assert.equal(crc32(Buffer.from('123456789', 'ascii')), 0xcbf43926);

  assert.equal(parseIpv4('0.0.0.0'), 0x00000000);
  assert.equal(parseIpv4('192.168.77.1'), 0xc0a84d01);
  assert.throws(() => parseIpv4('192.168.256.1'));
  assert.throws(() => parseIpv4('192.168.01.1'));

  assert.deepEqual(parseCidr('0.0.0.0/0'), { net: 0, mask: 0 });
  assert.deepEqual(parseCidr('198.51.100.42/24'), { net: 0xc6336400, mask: 0xffffff00 });
  assert.throws(() => parseCidr('1.2.3.4/33'));
  assert.throws(() => parseCidr('1.2.3.4/01'));

  assert.equal(normalizeDomain('Update.PlayStation.NET.'), 'update.playstation.net');
  assert.equal(reverseLabels('update.playstation.net'), 'net.playstation.update');
  assert.throws(() => normalizeDomain('bad..domain'));
  assert.throws(() => normalizeDomain('a'.repeat(64) + '.com'));
});

test('CP-02: dedup, sorted binary header counts, and 64 KiB slot overflow rejection', () => {
  const bin = compilePolicy({
    generation: 42,
    block: {
      ips: ['8.8.8.8', '1.1.1.1', '8.8.8.8'],
      cidrs: ['198.51.100.5/24'],
      domains: ['SONY.COM', 'sony.com', 'playstation.net.'],
    },
    allow: {
      ips: [],
      cidrs: [],
      domains: ['example.com'],
    },
  });

  assert.equal(bin.readUInt32LE(0), 0x50525441); // "ATRP"
  assert.equal(bin.readUInt16LE(4), 2);          // version 2 (sorted rev-label + offset index)
  assert.equal(bin.readUInt32LE(8), 42);         // generation
  assert.equal(bin.readUInt16LE(20), 2);         // unique block IPs
  assert.equal(bin.readUInt16LE(22), 1);         // block CIDRs
  assert.equal(bin.readUInt16LE(24), 2);         // unique block domains
  assert.equal(bin.readUInt16LE(30), 1);         // allow domains

  /* Sorted IPs: 1.1.1.1 before 8.8.8.8 */
  assert.equal(bin.readUInt32LE(40), 0x01010101);
  assert.equal(bin.readUInt32LE(44), 0x08080808);

  /* Payload CRC matches computed IEEE CRC32 */
  assert.equal(bin.readUInt32LE(16), crc32(bin.subarray(40)));

  /* Exceeding 512 KiB slot limit throws */
  const hugeDomains = Array.from({ length: 2400 }, (_, i) => `${'a'.repeat(220)}${String(i).padStart(4, '0')}.test`);
  assert.throws(() => compilePolicy({ generation: 1, block: { domains: hugeDomains }, allow: {} }));
});

test('CP-03: shared binary codec roundtrip and trailing-byte rejection', () => {
  const bin = compilePolicy({
    generation: 7,
    block: {
      ips: ['203.0.113.5'],
      cidrs: ['198.51.100.0/24'],
      domains: ['ads.example.com', 'sony.com'],
    },
    allow: {
      ips: ['1.1.1.1'],
      cidrs: [],
      domains: ['good.example.com'],
    },
  });
  const dec = decodePolicyBinaryV2(bin);
  assert.equal(dec.generation, 7);
  assert.equal(dec.truncated, false);
  assert.deepEqual(dec.block.ips, ['203.0.113.5']);
  assert.deepEqual(dec.block.cidrs, ['198.51.100.0/24']);
  assert.deepEqual(dec.block.domains.sort(), ['ads.example.com', 'sony.com']);
  assert.deepEqual(dec.allow.ips, ['1.1.1.1']);
  assert.deepEqual(dec.allow.domains, ['good.example.com']);

  const padded = Buffer.concat([bin, Buffer.from([0xff])]);
  assert.throws(() => decodePolicyBinaryV2(padded));
});

test('CP-04: slot-size validation rejects invalid/unaligned values and enforces 64 KiB boundary', () => {
  assert.equal(validatePolicySlotSize(65536), 65536);
  assert.equal(validatePolicySlotSize(524288), 524288);
  for (const bad of [NaN, 0, -4096, 2048, 65537, '65536', 2 * 1024 * 1024]) {
    assert.throws(() => validatePolicySlotSize(bad), `expected throw for slotSize=${bad}`);
  }
  for (const badMagic of [NaN, 0, -1, 0x100000000, 'ATRP']) {
    assert.throws(() => validatePolicyMagic(badMagic), `expected throw for magic=${badMagic}`);
  }

  // Exact 65,536-byte boundary vs 65,537-byte (+1 B) overflow
  const makeLabel = (ch, n) => ch.repeat(n);
  const exactDomains = Array.from(
    { length: 299 },
    (_, i) =>
      `${makeLabel('a', 52)}.${makeLabel('b', 52)}.${makeLabel('c', 52)}.${makeLabel('d', 50)}${String(i).padStart(3, '0')}.t`
  );
  let baseBin = compilePolicy({ generation: 1, block: { domains: exactDomains }, allow: {}, slotSize: 65536 });
  const extraTld = (65536 - baseBin.length) % 4;
  if (extraTld > 0) {
    exactDomains[exactDomains.length - 1] = exactDomains.at(-1) + 't'.repeat(extraTld);
    baseBin = compilePolicy({ generation: 1, block: { domains: exactDomains }, allow: {}, slotSize: 65536 });
  }
  const padBytes = 65536 - baseBin.length;
  assert.ok(padBytes >= 0 && padBytes % 4 === 0, `unexpected padBytes=${padBytes}`);
  const exactIps = Array.from({ length: padBytes / 4 }, (_, i) => `10.0.${(i >> 8) & 255}.${i & 255}`);
  const exact = compilePolicy({ generation: 1, block: { domains: exactDomains, ips: exactIps }, allow: {}, slotSize: 65536 });
  assert.equal(exact.length, 65536);

  // Add 1 byte to the last domain's TLD -> exactly 65,537 B
  const oneByteLonger = [...exactDomains.slice(0, -1), exactDomains.at(-1) + 't'];
  assert.throws(
    () => compilePolicy({ generation: 1, block: { domains: oneByteLonger, ips: exactIps }, allow: {}, slotSize: 65536 }),
    /65537 B.*65536 B/
  );

  // Subprocess regression: POLICY_SLOT_SIZE=abc must fail fast instead of becoming NaN
  const badEnv = spawnSync(process.execPath, ['scripts/compile-policy.mjs'], {
    env: { ...process.env, POLICY_SLOT_SIZE: 'abc' },
    encoding: 'utf8',
  });
  assert.notEqual(badEnv.status, 0);

  // Minimum 4096-byte slot resolves cleanly without throwing on default maxDomainPool
  const minCfg = resolveProfilePolicySettings({ policySlotSize: 4096 });
  assert.equal(minCfg.slotSize, 4096);
  assert.ok(minCfg.maxDomainPool > 0 && minCfg.maxDomainPool < 4096);
});

test('CP-05: generated/policy.bin matches active profile starter JSON counts', () => {
  const root = process.cwd();
  const policyPath = resolve(root, 'generated/policy.bin');
  if (!existsSync(policyPath)) {
    throw new Error('Run `npm run build:policy` before `npm run test:unit:js`');
  }
  const { paths, uiMeta } = loadProfileMeta(root);
  const { magic } = resolveProfilePolicySettings(uiMeta);
  const blockStarter = JSON.parse(readFileSync(paths.starterBlockPath, 'utf8'));
  const allowStarter = JSON.parse(readFileSync(paths.starterAllowPath, 'utf8'));
  const dec = decodePolicyBinaryV2(readFileSync(policyPath), { magic });
  assert.equal(dec.block.domains.length, (blockStarter.domains || []).length);
  assert.equal(dec.allow.domains.length, (allowStarter.domains || []).length);
});
