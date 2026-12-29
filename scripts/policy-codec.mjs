/*
 * Pure JS Policy v2 binary codec shared between Node build/test scripts and
 * the inlined browser admin UI (no Node built-ins; ES module exports stripped
 * by scripts/ui-profile-helper.mjs when bundling for ESP32).
 */
export const POLICY_CODEC_MAGIC = 0x50525441; // "ATRP"
export const POLICY_CODEC_VERSION = 2;
export const POLICY_CODEC_HEADER_SIZE = 40;
export const POLICY_CODEC_SLOT_SIZE = 524288; // 512 KiB default A/B slot
export const POLICY_CODEC_MIN_SLOT_SIZE = 4096;
export const POLICY_CODEC_MAX_SLOT_SIZE = 1048576; // 1 MiB safety cap per slot

export function validatePolicySlotSize(slotSize) {
  if (
    typeof slotSize !== 'number' ||
    !Number.isSafeInteger(slotSize) ||
    slotSize < POLICY_CODEC_MIN_SLOT_SIZE ||
    slotSize > POLICY_CODEC_MAX_SLOT_SIZE ||
    slotSize % 4096 !== 0
  ) {
    throw new Error(
      `Invalid policySlotSize (${slotSize}): must be a 4096-byte-aligned integer in ${POLICY_CODEC_MIN_SLOT_SIZE}..${POLICY_CODEC_MAX_SLOT_SIZE}`
    );
  }
  return slotSize;
}

export function validatePolicyMagic(magic) {
  if (typeof magic !== 'number' || !Number.isSafeInteger(magic) || magic <= 0 || magic > 0xffffffff) {
    throw new Error(`Invalid policyMagic (${magic}): must be a positive uint32 integer`);
  }
  return magic >>> 0;
}

export function policyCrc32(bytes) {
  let crc = 0xffffffff;
  for (let i = 0; i < bytes.length; i++) {
    crc ^= bytes[i];
    for (let b = 0; b < 8; b++) {
      const mask = -(crc & 1);
      crc = ((crc >>> 1) ^ (0xedb88320 & mask)) >>> 0;
    }
  }
  return (~crc) >>> 0;
}

export function policyParseIpv4(str) {
  const parts = String(str).trim().split('.');
  if (parts.length !== 4) throw new Error(`Invalid IPv4: ${str}`);
  let val = 0;
  for (const p of parts) {
    if (!/^(0|[1-9][0-9]{0,2})$/.test(p)) throw new Error(`Invalid IPv4 octet in: ${str}`);
    const n = Number(p);
    if (n < 0 || n > 255) throw new Error(`IPv4 octet out of range in: ${str}`);
    val = ((val << 8) | n) >>> 0;
  }
  return val;
}

export function policyParseCidr(str) {
  const [ipStr, prefixStr] = String(str).trim().split('/');
  if (prefixStr === undefined || !/^(0|[1-9][0-9]?)$/.test(prefixStr)) {
    throw new Error(`Invalid CIDR: ${str}`);
  }
  const prefix = Number(prefixStr);
  if (prefix < 0 || prefix > 32) throw new Error(`CIDR prefix out of range: ${str}`);
  const mask = prefix === 0 ? 0 : (0xffffffff << (32 - prefix)) >>> 0;
  const net = (policyParseIpv4(ipStr) & mask) >>> 0;
  return { net, mask };
}

export function policyNormalizeDomain(raw) {
  let d = String(raw).trim().toLowerCase();
  if (d.endsWith('.')) d = d.slice(0, -1);
  if (!d || d.length > 253) throw new Error(`Invalid domain: ${raw}`);
  const labels = d.split('.');
  for (const label of labels) {
    if (!label || label.length > 63 || !/^[a-z0-9_-]+$/.test(label)) {
      throw new Error(`Invalid domain label in: ${raw}`);
    }
  }
  return d;
}

export function policyReverseLabels(norm) {
  return String(norm).split('.').reverse().join('.');
}

function encodeSortedDomainSection(domains) {
  const revs = [...new Set((domains || []).map((d) => policyReverseLabels(policyNormalizeDomain(d))))].sort(
    (a, b) => (a < b ? -1 : a > b ? 1 : 0)
  );
  let poolLen = 0;
  for (const r of revs) {
    if (r.length > 253) throw new Error(`Domain too long: ${r}`);
    poolLen += 1 + r.length;
  }
  const idx = new Uint8Array(revs.length * 4);
  const blob = new Uint8Array(poolLen);
  const iv = new DataView(idx.buffer);
  let rel = 0;
  for (let i = 0; i < revs.length; i++) {
    const s = revs[i];
    iv.setUint32(i * 4, rel, true);
    blob[rel++] = s.length;
    for (let j = 0; j < s.length; j++) blob[rel++] = s.charCodeAt(j);
  }
  return { count: revs.length, idx, blob };
}

export function compilePolicyBinaryV2({
  generation = 1,
  block = {},
  allow = {},
  magic = POLICY_CODEC_MAGIC,
  slotSize = POLICY_CODEC_SLOT_SIZE,
} = {}) {
  const validMagic = validatePolicyMagic(magic);
  const validSlotSize = validatePolicySlotSize(slotSize);
  const bIps = [...new Set((block.ips || []).map(policyParseIpv4))].sort((a, b) => a - b);
  const aIps = [...new Set((allow.ips || []).map(policyParseIpv4))].sort((a, b) => a - b);
  const bCidrs = (block.cidrs || []).map(policyParseCidr);
  const aCidrs = (allow.cidrs || []).map(policyParseCidr);
  const bDom = encodeSortedDomainSection(block.domains);
  const aDom = encodeSortedDomainSection(allow.domains);

  const payloadLen =
    bIps.length * 4 + bCidrs.length * 8 +
    aIps.length * 4 + aCidrs.length * 8 +
    bDom.idx.length + bDom.blob.length +
    aDom.idx.length + aDom.blob.length;
  const totalLen = POLICY_CODEC_HEADER_SIZE + payloadLen;
  if (totalLen > validSlotSize) {
    throw new Error(`Compiled policy (${totalLen} B) exceeds slot limit (${validSlotSize} B)`);
  }

  const out = new Uint8Array(totalLen);
  const dv = new DataView(out.buffer);
  let off = POLICY_CODEC_HEADER_SIZE;
  for (const ip of bIps) { dv.setUint32(off, ip, true); off += 4; }
  for (const c of bCidrs) { dv.setUint32(off, c.net, true); dv.setUint32(off + 4, c.mask, true); off += 8; }
  for (const ip of aIps) { dv.setUint32(off, ip, true); off += 4; }
  for (const c of aCidrs) { dv.setUint32(off, c.net, true); dv.setUint32(off + 4, c.mask, true); off += 8; }
  out.set(bDom.idx, off); off += bDom.idx.length;
  out.set(bDom.blob, off); off += bDom.blob.length;
  out.set(aDom.idx, off); off += aDom.idx.length;
  out.set(aDom.blob, off);

  const crc = policyCrc32(out.subarray(POLICY_CODEC_HEADER_SIZE));
  dv.setUint32(0, validMagic, true);
  dv.setUint16(4, POLICY_CODEC_VERSION, true);
  dv.setUint16(6, 0, true);
  dv.setUint32(8, generation >>> 0, true);
  dv.setUint32(12, payloadLen, true);
  dv.setUint32(16, crc, true);
  dv.setUint16(20, bIps.length, true);
  dv.setUint16(22, bCidrs.length, true);
  dv.setUint16(24, bDom.count, true);
  dv.setUint16(26, aIps.length, true);
  dv.setUint16(28, aCidrs.length, true);
  dv.setUint16(30, aDom.count, true);
  dv.setUint32(32, bDom.blob.length, true);
  dv.setUint32(36, aDom.blob.length, true);
  return out;
}

export function decodePolicyBinaryV2(buf, { magic = POLICY_CODEC_MAGIC } = {}) {
  const validMagic = validatePolicyMagic(magic);
  const u8 = new Uint8Array(buf);
  if (u8.length < POLICY_CODEC_HEADER_SIZE) throw new Error('Binary policy too small');
  const dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength);
  if (dv.getUint32(0, true) !== validMagic) throw new Error('Unexpected policy magic');
  if (dv.getUint16(4, true) !== POLICY_CODEC_VERSION) throw new Error('Unexpected policy version');
  const generation = dv.getUint32(8, true);
  const payloadLen = dv.getUint32(12, true);
  const storedCrc = dv.getUint32(16, true);
  if (POLICY_CODEC_HEADER_SIZE + payloadLen !== u8.length) throw new Error('Policy length mismatch');
  if (policyCrc32(u8.subarray(POLICY_CODEC_HEADER_SIZE)) !== storedCrc) {
    throw new Error('Policy CRC32 mismatch');
  }

  const bIpN = dv.getUint16(20, true);
  const bCidrN = dv.getUint16(22, true);
  const bDomN = dv.getUint16(24, true);
  const aIpN = dv.getUint16(26, true);
  const aCidrN = dv.getUint16(28, true);
  const aDomN = dv.getUint16(30, true);
  const bDomBytes = dv.getUint32(32, true);
  const aDomBytes = dv.getUint32(36, true);

  const fmtIp = (v) => `${(v >>> 24) & 255}.${(v >>> 16) & 255}.${(v >>> 8) & 255}.${v & 255}`;
  const fmtCidr = (net, mask) => {
    let pref = 0;
    for (let b = 31; b >= 0; b--) {
      if ((mask & (1 << b)) !== 0) pref++;
      else break;
    }
    return `${fmtIp(net)}/${pref}`;
  };
  const decDom = (blobOff, domCount, domBytes) => {
    const out = [];
    let p = blobOff;
    const end = blobOff + domBytes;
    while (p < end && out.length < domCount) {
      const l = u8[p++];
      if (l === 0 || p + l > end) break;
      let rev = '';
      for (let i = 0; i < l; i++) rev += String.fromCharCode(u8[p++]);
      out.push(policyReverseLabels(rev));
    }
    return out;
  };

  let off = POLICY_CODEC_HEADER_SIZE;
  const bIps = [];
  for (let i = 0; i < bIpN; i++) { bIps.push(fmtIp(dv.getUint32(off, true))); off += 4; }
  const bCidrs = [];
  for (let i = 0; i < bCidrN; i++) { bCidrs.push(fmtCidr(dv.getUint32(off, true), dv.getUint32(off + 4, true))); off += 8; }
  const aIps = [];
  for (let i = 0; i < aIpN; i++) { aIps.push(fmtIp(dv.getUint32(off, true))); off += 4; }
  const aCidrs = [];
  for (let i = 0; i < aCidrN; i++) { aCidrs.push(fmtCidr(dv.getUint32(off, true), dv.getUint32(off + 4, true))); off += 8; }
  off += bDomN * 4;
  const bDoms = decDom(off, bDomN, bDomBytes);
  off += bDomBytes;
  off += aDomN * 4;
  const aDoms = decDom(off, aDomN, aDomBytes);

  return {
    generation,
    truncated: false,
    block: { ips: bIps, cidrs: bCidrs, domains: bDoms },
    allow: { ips: aIps, cidrs: aCidrs, domains: aDoms },
  };
}
