import { existsSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';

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
  const renderedHtml = html
    .replaceAll('__PROFILE_TITLE__', uiMeta.title || 'airtrap router')
    .replaceAll('__TARGET_LABEL__', uiMeta.targetLabel || 'Target')
    .replaceAll('__BLOCKLIST_MODE_LABEL__', uiMeta.blocklistModeLabel || 'Blocklist (Curated / Custom)')
    .replaceAll('__TRAINING_HELP__', uiMeta.trainingHelp || '')
    .replaceAll('__EXCEPTION_HELP__', uiMeta.exceptionHelp || '')
    .replaceAll('__QUICKLINK_HINT__', uiMeta.quicklinkHint || '')
    .replaceAll('__DEFAULT_TARGET_ALIAS__', uiMeta.defaultTargetAlias || 'target.local');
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
