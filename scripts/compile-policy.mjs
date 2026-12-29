#!/usr/bin/env node
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import {
  POLICY_CODEC_MAGIC,
  POLICY_CODEC_SLOT_SIZE,
  compilePolicyBinaryV2,
  policyCrc32,
  policyNormalizeDomain,
  policyParseCidr,
  policyParseIpv4,
  policyReverseLabels,
  validatePolicyMagic,
  validatePolicySlotSize,
} from './policy-codec.mjs';

function parseStrictIntEnv(name, raw) {
  const s = String(raw).trim();
  if (!/^(?:0x[0-9a-fA-F]+|\d+)$/.test(s)) {
    throw new Error(`Invalid ${name} env value: "${raw}"`);
  }
  return Number(s);
}

function resolveProfilePolicyConfig(root = process.cwd()) {
  const profileName = process.env.AIRTRAP_PROFILE || 'airtrap';
  const metaPath = resolve(root, 'profiles', profileName, 'ui_meta.json');
  const meta = existsSync(metaPath) ? JSON.parse(readFileSync(metaPath, 'utf8')) : {};
  const rawMagic =
    process.env.POLICY_MAGIC !== undefined
      ? parseStrictIntEnv('POLICY_MAGIC', process.env.POLICY_MAGIC)
      : meta.policyMagic !== undefined && meta.policyMagic !== null
        ? Number(meta.policyMagic)
        : POLICY_CODEC_MAGIC;
  const rawSlotSize =
    process.env.POLICY_SLOT_SIZE !== undefined
      ? parseStrictIntEnv('POLICY_SLOT_SIZE', process.env.POLICY_SLOT_SIZE)
      : meta.policySlotSize !== undefined && meta.policySlotSize !== null
        ? Number(meta.policySlotSize)
        : POLICY_CODEC_SLOT_SIZE;
  return {
    magic: validatePolicyMagic(rawMagic),
    slotSize: validatePolicySlotSize(rawSlotSize),
  };
}

const { magic: POLICY_MAGIC, slotSize: POLICY_SLOT_SIZE } = resolveProfilePolicyConfig();

export const crc32 = policyCrc32;
export const parseIpv4 = policyParseIpv4;
export const parseCidr = policyParseCidr;
export const normalizeDomain = policyNormalizeDomain;
export const reverseLabels = policyReverseLabels;

export function compilePolicy({ generation = 1, block = {}, allow = {}, slotSize = POLICY_SLOT_SIZE }) {
  return Buffer.from(
    compilePolicyBinaryV2({
      generation,
      block,
      allow,
      magic: POLICY_MAGIC,
      slotSize,
    })
  );
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const root = process.cwd();
  const profileName = process.env.AIRTRAP_PROFILE || 'airtrap';
  const profileBlock = resolve(root, 'profiles', profileName, 'blocklist.starter.json');
  const profileAllow = resolve(root, 'profiles', profileName, 'allowlist.starter.json');
  const defaultBlock = existsSync(profileBlock) ? profileBlock : resolve(root, 'policy/blocklist.starter.json');
  const defaultAllow = existsSync(profileAllow) ? profileAllow : resolve(root, 'policy/allowlist.starter.json');
  const blockPath = process.argv[2] ? resolve(root, process.argv[2]) : defaultBlock;
  const allowPath = process.argv[3] ? resolve(root, process.argv[3]) : defaultAllow;
  const outPath = resolve(root, process.argv[4] ?? 'generated/policy.bin');

  const block = JSON.parse(readFileSync(blockPath, 'utf8'));
  const allow = JSON.parse(readFileSync(allowPath, 'utf8'));
  const bin = compilePolicy({ generation: 1, block, allow });

  mkdirSync(dirname(outPath), { recursive: true });
  writeFileSync(outPath, bin);
  console.log(
    `[compile-policy] Profile: ${profileName} | Magic: 0x${POLICY_MAGIC.toString(16).padStart(8, '0')} | Wrote ${bin.length} bytes to ${outPath} ` +
      `(v2, block: ${block.domains?.length ?? 0} domains, ${block.ips?.length ?? 0} IPs, ${block.cidrs?.length ?? 0} CIDRs; ` +
      `allow: ${allow.domains?.length ?? 0} domains, ${allow.ips?.length ?? 0} IPs, ${allow.cidrs?.length ?? 0} CIDRs)`
  );
}
