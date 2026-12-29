import assert from 'node:assert/strict';
import test from 'node:test';
import {
  compilePolicy,
  crc32,
  normalizeDomain,
  parseCidr,
  parseIpv4,
  reverseLabels,
} from '../../../scripts/compile-policy.mjs';
import { decodePolicyBinaryV2 } from '../../../scripts/policy-codec.mjs';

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
