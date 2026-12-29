import { existsSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import {
  POLICY_CODEC_MAGIC,
  POLICY_CODEC_SLOT_SIZE,
  validatePolicyMagic,
  validatePolicySlotSize,
} from './policy-codec.mjs';

export function resolveProfilePolicySettings(uiMeta = {}) {
  const magic = validatePolicyMagic(
    uiMeta.policyMagic !== undefined && uiMeta.policyMagic !== null
      ? Number(uiMeta.policyMagic)
      : POLICY_CODEC_MAGIC
  );
  const slotSize = validatePolicySlotSize(
    uiMeta.policySlotSize !== undefined && uiMeta.policySlotSize !== null
      ? Number(uiMeta.policySlotSize)
      : POLICY_CODEC_SLOT_SIZE
  );
  const maxDomains =
    uiMeta.maxDomains !== undefined && uiMeta.maxDomains !== null ? Number(uiMeta.maxDomains) : 25000;
  if (!Number.isSafeInteger(maxDomains) || maxDomains <= 0) {
    throw new Error(`Invalid maxDomains (${uiMeta.maxDomains}): must be a positive integer`);
  }
  const defaultPool = Math.min(slotSize - 1, Math.max(4096, Math.floor(slotSize * 0.85)));
  const maxDomainPool =
    uiMeta.maxDomainPool !== undefined && uiMeta.maxDomainPool !== null
      ? Number(uiMeta.maxDomainPool)
      : defaultPool;
  if (!Number.isSafeInteger(maxDomainPool) || maxDomainPool <= 0 || maxDomainPool >= slotSize) {
    throw new Error(
      `Invalid maxDomainPool (${uiMeta.maxDomainPool}): must be an integer in 1..${slotSize - 1}`
    );
  }
  return { magic, slotSize, maxDomains, maxDomainPool };
}

export function resolveProfilePaths(root = process.cwd(), profileName = process.env.AIRTRAP_PROFILE || 'airtrap') {
  const profileDir = resolve(root, 'profiles', profileName);
  const profileBlock = resolve(profileDir, 'blocklist.starter.json');
  const profileAllow = resolve(profileDir, 'allowlist.starter.json');
  return {
    profileName,
    profileDir,
    uiMetaPath: resolve(profileDir, 'ui_meta.json'),
    presetsPath: resolve(profileDir, 'presets.json'),
    starterBlockPath: existsSync(profileBlock) ? profileBlock : resolve(root, 'policy/blocklist.starter.json'),
    starterAllowPath: existsSync(profileAllow) ? profileAllow : resolve(root, 'policy/allowlist.starter.json'),
  };
}

export function loadProfileMeta(root = process.cwd(), profileName = process.env.AIRTRAP_PROFILE || 'airtrap') {
  const paths = resolveProfilePaths(root, profileName);
  const uiMeta = JSON.parse(readFileSync(paths.uiMetaPath, 'utf8'));
  const presets = JSON.parse(readFileSync(paths.presetsPath, 'utf8'));
  return { paths, uiMeta, presets };
}

export function renderUiHtml({ html, css, js, uiMeta, presets, minifyCss = false }) {
  const profilePayload = {
    ...uiMeta,
    blockPresets: presets.block || [],
    allowPresets: presets.allow || [],
  };
  const { slotSize } = resolveProfilePolicySettings(uiMeta);
  const renderedHtml = html
    .replaceAll('__PROFILE_TITLE__', uiMeta.title || 'airtrap router')
    .replaceAll('__TARGET_LABEL__', uiMeta.targetLabel || 'Target')
    .replaceAll('__BLOCKLIST_MODE_LABEL__', uiMeta.blocklistModeLabel || 'Blocklist (Curated / Custom)')
    .replaceAll('__TRAINING_HELP__', uiMeta.trainingHelp || '')
    .replaceAll('__EXCEPTION_HELP__', uiMeta.exceptionHelp || '')
    .replaceAll('__QUICKLINK_HINT__', uiMeta.quicklinkHint || '')
    .replaceAll('__DEFAULT_TARGET_ALIAS__', uiMeta.defaultTargetAlias || 'target.local')
    .replaceAll('__POLICY_SLOT_KB__', String(Math.round(slotSize / 1024)));
  const styleBody = minifyCss
    ? css.replace(/\/\*[\s\S]*?\*\//g, '').replace(/\s+/g, ' ').trim()
    : css;
  const codecSrc = readFileSync(resolve(process.cwd(), 'scripts/policy-codec.mjs'), 'utf8')
    .replace(/^export\s+/gm, '')
    .trim();
  const profileJson = JSON.stringify(profilePayload).replace(/<\/script/gi, '<\\/script');
  const scriptBody = js.trim().replace(/<\/script/gi, '<\\/script');
  return renderedHtml
    .replace('<link rel="stylesheet" href="style.css">', `<style>${styleBody}</style>`)
    .replace(
      '<script src="app.js"></script>',
      `<script>window.__AIRTRAP_PROFILE__=${profileJson};</script><script>${codecSrc}</script><script>${scriptBody}</script>`
    );
}
