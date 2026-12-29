(() => {
  const PROFILE = window.__AIRTRAP_PROFILE__ || {};
  const MAX_LINKS = 16;
  const MAX_LINK_LABEL = 32;
  const MAX_LINK_URL = 128;
  const MAX_JSON_BYTES = 32768;
  const POLICY_MAGIC = Number(PROFILE.policyMagic || 0x50525441) >>> 0;
  const POLICY_VERSION = 2;
  const POLICY_HEADER_SIZE = 40;
  const POLICY_SLOT_RAW = Number(PROFILE.policySlotSize ?? 524288);
  const POLICY_SLOT_SIZE =
    Number.isSafeInteger(POLICY_SLOT_RAW) && POLICY_SLOT_RAW >= 4096 && POLICY_SLOT_RAW % 4096 === 0
      ? POLICY_SLOT_RAW
      : 524288;
  const POLICY_SLOT_KB = Math.round(POLICY_SLOT_SIZE / 1024);
  const MAX_POOL_RAW = Number(PROFILE.maxDomainPool ?? 0);
  const MAX_DOMAIN_POOL =
    Number.isSafeInteger(MAX_POOL_RAW) && MAX_POOL_RAW > 0 && MAX_POOL_RAW < POLICY_SLOT_SIZE
      ? MAX_POOL_RAW
      : Math.min(POLICY_SLOT_SIZE - 1, Math.max(4096, Math.floor(POLICY_SLOT_SIZE * 0.85)));
  const MAX_IPS = 256;
  const MAX_CIDRS = 128;
  const MAX_DOM_RAW = Number(PROFILE.maxDomains ?? 0);
  const MAX_DOMAINS = Number.isSafeInteger(MAX_DOM_RAW) && MAX_DOM_RAW > 0 ? MAX_DOM_RAW : 25000;
  const PROFILE_TITLE = PROFILE.title || 'airtrap router';
  const PROFILE_SLUG = String(PROFILE.name || 'airtrap').toLowerCase().replace(/[^a-z0-9_-]+/g, '-');

  const TARGET_LABEL = PROFILE.targetLabel || 'Target';
  const DEFAULT_TARGET_ALIAS = PROFILE.defaultTargetAlias || 'target.local';
  const DEFAULT_LINK_ENTRIES = Array.isArray(PROFILE.defaultQuicklinks) ? PROFILE.defaultQuicklinks : [];

  /* Preset lists injected from profiles/<name>/presets.json (+ optional fetched external lists) */
  const BLOCK_PRESETS = Array.isArray(PROFILE.blockPresets) ? PROFILE.blockPresets : [];
  const ALLOW_PRESETS = Array.isArray(PROFILE.allowPresets) ? PROFILE.allowPresets : [];

  let csrf = '';
  let passwordRequired = false;
  let lastStatus = null;
  let lastProbeMap = new Map();
  let probeTimer = null;
  let probeInFlight = false;
  let connectedClients = [];
  let savedReservations = [];
  let savedTargetIp = '';
  let savedTargetAlias = DEFAULT_TARGET_ALIAS;
  let activePolicy = { generation: 0, block: { domains: [], ips: [], cidrs: [] }, allow: { domains: [], ips: [], cidrs: [] } };
  let customBlockText = '';
  let customAllowText = '';
  let enabledBlockPresets = new Set();
  let enabledAllowPresets = new Set();
  let customBlockEnabled = false;
  let customAllowEnabled = false;
  let lastDnsEntries = [];
  let selectedDnsKey = '';
  const MULTI_PART_TLDS = new Set(['co.uk', 'org.uk', 'gov.uk', 'ac.uk', 'com.au', 'net.au', 'org.au', 'co.jp', 'ne.jp', 'or.jp', 'co.nz', 'com.br', 'co.kr', 'co.in']);
  const $ = (id) => document.getElementById(id);

  function setMsg(id, text, kind = '') {
    const el = $(id);
    el.textContent = text;
    el.className = kind ? `msg ${kind}` : 'msg';
  }

  function setBusy(btn, busy, label) {
    if (!btn) return;
    if (busy) {
      btn.dataset.orig = btn.textContent;
      btn.disabled = true;
      if (label) btn.textContent = label;
    } else {
      btn.disabled = false;
      if (btn.dataset.orig) btn.textContent = btn.dataset.orig;
    }
  }

  function validIpv4(s) {
    const parts = String(s).split('.');
    return parts.length === 4 && parts.every((p) => /^(0|[1-9]\d{0,2})$/.test(p) && Number(p) <= 255);
  }

  function validCidr(s) {
    const parts = String(s).split('/');
    return parts.length === 2 && /^(0|[1-9]\d?)$/.test(parts[1]) && Number(parts[1]) <= 32 && validIpv4(parts[0]);
  }

  function validDomain(s) {
    let d = String(s).toLowerCase();
    if (d.endsWith('.')) d = d.slice(0, -1);
    if (!d || d.length > 253) return false;
    return d.split('.').every((l) => l && l.length <= 63 && /^[a-z0-9_-]+$/.test(l));
  }

  /* Accepts plain domains/IPs/CIDRs separated by newlines or commas, plus hosts (0.0.0.0 d) & ABP (||d^) */
  function parseEntryList(raw) {
    const out = { domains: [], ips: [], cidrs: [], errors: [] };
    const tokens = String(raw || '').split(/[\n,;]+/);
    for (let line of tokens) {
      line = line.trim();
      if (!line || line.startsWith('!')) continue;
      line = line.replace(/#.*$/, '').trim();
      if (!line) continue;
      /* Strip hosts prefix (e.g. "0.0.0.0 domain" or "127.0.0.1 domain") */
      const hostsMatch = line.match(/^(?:0\.0\.0\.0|127\.0\.0\.1)\s+(\S+)$/);
      if (hostsMatch) line = hostsMatch[1];
      /* Strip dnsmasq "address=/domain/0.0.0.0" */
      const dmMatch = line.match(/^address=\/([^/]+)\//i);
      if (dmMatch) line = dmMatch[1];
      /* Strip Adblock "||domain^" */
      if (line.startsWith('||')) line = line.slice(2).replace(/\^.*$/, '');
      if (line.startsWith('*.')) line = line.slice(2);
      line = line.trim().toLowerCase().replace(/\.$/, '');
      if (!line) continue;
      if (validIpv4(line)) out.ips.push(line);
      else if (validCidr(line)) out.cidrs.push(line);
      else if (validDomain(line)) out.domains.push(line);
      else out.errors.push(`Invalid entry: "${line}"`);
    }
    return out;
  }

  function formatSection(sec) {
    return [...(sec?.domains || []), ...(sec?.ips || []), ...(sec?.cidrs || [])];
  }

  function syncFilterCardsForMode(mode) {
    const isAllow = mode === 'allowlist';
    $('blocklist-card').classList.toggle('hidden', isAllow);
    $('allowlist-card').classList.toggle('hidden', !isAllow);
  }

  function buildCombinedPolicy() {
    const block = { domains: new Set(), ips: new Set(), cidrs: new Set() };
    const allow = { domains: new Set(), ips: new Set(), cidrs: new Set() };
    const errors = [];

    for (const p of BLOCK_PRESETS) {
      if (!enabledBlockPresets.has(p.id)) continue;
      for (const e of p.entries) {
        if (validIpv4(e)) block.ips.add(e);
        else if (validCidr(e)) block.cidrs.add(e);
        else block.domains.add(e);
      }
    }
    for (const p of ALLOW_PRESETS) {
      if (!enabledAllowPresets.has(p.id)) continue;
      for (const e of p.entries) {
        if (validIpv4(e)) allow.ips.add(e);
        else if (validCidr(e)) allow.cidrs.add(e);
        else allow.domains.add(e);
      }
    }
    if (customBlockEnabled) {
      const cb = parseEntryList(customBlockText);
      errors.push(...cb.errors.map((e) => `Custom list: ${e}`));
      for (const d of cb.domains) block.domains.add(d);
      for (const i of cb.ips) block.ips.add(i);
      for (const c of cb.cidrs) block.cidrs.add(c);
    }
    if (customAllowEnabled) {
      const ca = parseEntryList(customAllowText);
      errors.push(...ca.errors.map((e) => `Custom exceptions/whitelist: ${e}`));
      for (const d of ca.domains) allow.domains.add(d);
      for (const i of ca.ips) allow.ips.add(i);
      for (const c of ca.cidrs) allow.cidrs.add(c);
    }

    const policy = {
      block: { domains: [...block.domains], ips: [...block.ips], cidrs: [...block.cidrs] },
      allow: { domains: [...allow.domains], ips: [...allow.ips], cidrs: [...allow.cidrs] },
    };

    for (const [name, sec] of [['block', policy.block], ['allow', policy.allow]]) {
      if (sec.ips.length > MAX_IPS) errors.push(`${name}: max ${MAX_IPS} IPs`);
      if (sec.cidrs.length > MAX_CIDRS) errors.push(`${name}: max ${MAX_CIDRS} CIDRs`);
      if (sec.domains.length > MAX_DOMAINS) errors.push(`${name}: max ${MAX_DOMAINS} domains`);
      const pool = sec.domains.reduce((n, d) => n + d.length + 1, 0);
      if (pool > MAX_DOMAIN_POOL) errors.push(`${name}: domains exceed pool limit (${pool}/${MAX_DOMAIN_POOL} B)`);
    }

    const bDomBytes = policy.block.domains.reduce((n, d) => n + d.length + 1, 0);
    const aDomBytes = policy.allow.domains.reduce((n, d) => n + d.length + 1, 0);
    const binEst =
      POLICY_HEADER_SIZE +
      (policy.block.ips.length + policy.allow.ips.length) * 4 +
      (policy.block.cidrs.length + policy.allow.cidrs.length) * 8 +
      (policy.block.domains.length + policy.allow.domains.length) * 4 +
      bDomBytes + aDomBytes;
    if (binEst > POLICY_SLOT_SIZE) errors.push(`Exceeds ${POLICY_SLOT_KB} KiB policy slot (${binEst} B)`);

    const kb = (binEst / 1024).toFixed(binEst < 1024 ? 1 : 0);
    const pct = Math.round((binEst / POLICY_SLOT_SIZE) * 100);
    const nearTag = binEst >= POLICY_SLOT_SIZE * 0.85 ? ` (${pct}% full!)` : '';
    return {
      ok: errors.length === 0,
      policy,
      errors,
      meta: `${binEst < 1024 ? `${binEst} B` : `${kb}K`} / ${POLICY_SLOT_KB}K${nearTag}`,
    };
  }

  function updatePolicyMeta() {
    const c = buildCombinedPolicy();
    $('policy-meta').textContent = c.meta;
    $('policy-meta-alw').textContent = c.meta;
    const msg = c.ok ? '' : c.errors[0];
    const kind = c.ok ? '' : 'err';
    setMsg('policy-msg', msg, kind);
    setMsg('policy-msg-alw', msg, kind);
  }

  function renderChecksGroup(boxId, presets, enabledSet, customLabel, customChecked, onCustomToggle) {
    const box = $(boxId);
    box.innerHTML = '';
    for (const p of presets) {
      const lbl = document.createElement('label');
      lbl.className = 'chk';
      const cb = document.createElement('input');
      cb.type = 'checkbox';
      cb.checked = enabledSet.has(p.id);
      cb.addEventListener('change', () => {
        if (cb.checked) enabledSet.add(p.id);
        else enabledSet.delete(p.id);
        updatePolicyMeta();
      });
      lbl.append(cb, document.createTextNode(p.label));
      box.appendChild(lbl);
    }
    const clbl = document.createElement('label');
    clbl.className = 'chk';
    const ccb = document.createElement('input');
    ccb.type = 'checkbox';
    ccb.checked = customChecked;
    ccb.addEventListener('change', () => {
      onCustomToggle(ccb.checked);
      updatePolicyMeta();
    });
    clbl.append(ccb, document.createTextNode(customLabel));
    box.appendChild(clbl);
  }

  function populateSelectGroup(selId, activeLabel, presets, customLabel) {
    const sel = $(selId);
    const prev = sel.value;
    sel.innerHTML = '';
    const opts = [
      ['active', activeLabel],
      ...presets.map((p) => [`preset:${p.id}`, p.label]),
      ['custom', customLabel],
    ];
    for (const [val, label] of opts) {
      const o = document.createElement('option');
      o.value = val;
      o.textContent = label;
      sel.appendChild(o);
    }
    if (opts.some(([val]) => val === prev)) sel.value = prev;
  }

  function syncOneEditor(selId, edId, hintId, presets, activeSec, customText, customPlaceholder, activeLabel) {
    const sel = $(selId).value;
    const ed = $(edId);
    const hint = $(hintId);
    if (sel === 'active') {
      ed.readOnly = true;
      ed.placeholder = '';
      const list = formatSection(activeSec);
      hint.textContent = `Active on device — read-only snapshot (gen ${activePolicy.generation || 0}).`;
      ed.value = list.length ? list.join('\n') : '(none)';
    } else if (sel.startsWith('preset:')) {
      const p = presets.find((x) => x.id === sel.slice(7));
      ed.readOnly = true;
      ed.placeholder = '';
      hint.textContent = 'Read-only preset. Toggle its checkbox above to enable/disable it.';
      ed.value = p ? p.entries.join('\n') : '';
    } else {
      ed.readOnly = false;
      ed.placeholder = customPlaceholder;
      hint.textContent = 'Editable (newline/comma separated). Accepts domains, IPs, CIDRs, hosts (0.0.0.0 x), ||x^, #/! comments.';
      ed.value = customText;
    }
    void activeLabel;
  }

  function syncAllFilterEditors() {
    syncOneEditor('blk-select', 'blk-editor', 'blk-hint', BLOCK_PRESETS, activePolicy.block, customBlockText, '# Sample (not active until typed):\nfoo.bar', 'Active Blocklist');
    syncOneEditor('exc-select', 'exc-editor', 'exc-hint', ALLOW_PRESETS, activePolicy.allow, customAllowText, '# Sample (not active until typed):\nbar.baz', 'Active Exceptions');
    syncOneEditor('alw-select', 'alw-editor', 'alw-hint', ALLOW_PRESETS, activePolicy.allow, customAllowText, '# Sample (not active until typed):\nbar.baz', 'Active Whitelist');
    updatePolicyMeta();
  }

  function renderFilterControls() {
    renderChecksGroup('blk-checks', BLOCK_PRESETS, enabledBlockPresets, 'Custom List', customBlockEnabled, (v) => { customBlockEnabled = v; });
    renderChecksGroup('exc-checks', ALLOW_PRESETS, enabledAllowPresets, 'Custom Exceptions', customAllowEnabled, (v) => { customAllowEnabled = v; });
    renderChecksGroup('alw-checks', ALLOW_PRESETS, enabledAllowPresets, 'Custom Whitelist', customAllowEnabled, (v) => {
      customAllowEnabled = v;
      renderFilterControls();
    });
    populateSelectGroup('blk-select', 'Active Blocklist', BLOCK_PRESETS, 'Custom List');
    populateSelectGroup('exc-select', 'Active Exceptions', ALLOW_PRESETS, 'Custom Exceptions');
    populateSelectGroup('alw-select', 'Active Whitelist', ALLOW_PRESETS, 'Custom Whitelist');
    syncAllFilterEditors();
  }

  function hydrateListsFromActivePolicy(pol) {
    activePolicy = pol || activePolicy;
    enabledBlockPresets.clear();
    enabledAllowPresets.clear();
    const blkAll = new Set(formatSection(pol.block));
    const alwAll = new Set(formatSection(pol.allow));

    for (const p of BLOCK_PRESETS) {
      if (p.entries.length > 0 && p.entries.every((e) => blkAll.has(e))) enabledBlockPresets.add(p.id);
    }
    for (const p of ALLOW_PRESETS) {
      if (p.entries.length > 0 && p.entries.every((e) => alwAll.has(e))) enabledAllowPresets.add(p.id);
    }
    for (const p of BLOCK_PRESETS) {
      if (!enabledBlockPresets.has(p.id)) continue;
      for (const e of p.entries) blkAll.delete(e);
    }
    for (const p of ALLOW_PRESETS) {
      if (!enabledAllowPresets.has(p.id)) continue;
      for (const e of p.entries) alwAll.delete(e);
    }
    customBlockText = [...blkAll].join('\n');
    customAllowText = [...alwAll].join('\n');
    customBlockEnabled = customBlockText.length > 0;
    customAllowEnabled = customAllowText.length > 0;
    renderFilterControls();
  }

  function getSelectedTargetOption() {
    const sel = $('target-ip-sel');
    if (sel.value === '__custom__') {
      return { ip: $('target-ip-custom').value.trim(), mac: '' };
    }
    const opt = sel.options[sel.selectedIndex];
    return { ip: sel.value.trim(), mac: opt?.dataset?.mac || '' };
  }

  function getSelectedTargetIp() {
    return getSelectedTargetOption().ip;
  }

  function findSavedTargetReservation() {
    return (savedReservations || []).find((r) => r.profile === 'target') || null;
  }

  function populateTargetIpSelect(connected, preferredIp) {
    const sel = $('target-ip-sel');
    const seen = new Set();
    const targetResv = findSavedTargetReservation();
    const targetMac = (targetResv?.mac || '').toUpperCase();
    let matchedTargetIp = '';
    sel.innerHTML = '';

    for (const c of connected || []) {
      const mac = (c.mac || '').toUpperCase();
      if (!c.ip) {
        const pend = document.createElement('option');
        pend.value = '';
        pend.disabled = true;
        pend.textContent = `${mac} (no DHCP IP yet)`;
        sel.appendChild(pend);
        continue;
      }
      if (seen.has(c.ip)) continue;
      seen.add(c.ip);
      const isSavedTarget = targetMac && mac === targetMac;
      if (isSavedTarget) matchedTargetIp = c.ip;
      const opt = document.createElement('option');
      opt.value = c.ip;
      opt.dataset.mac = mac;
      opt.textContent = `${c.ip} (${mac})${isSavedTarget ? ` ★ saved ${TARGET_LABEL}` : ''}`;
      sel.appendChild(opt);
    }

    if (targetResv?.ip && validIpv4(targetResv.ip) && !seen.has(targetResv.ip)) {
      const resvOpt = document.createElement('option');
      resvOpt.value = targetResv.ip;
      resvOpt.dataset.mac = targetMac;
      resvOpt.textContent = `${targetResv.ip} (${targetMac}) ★ saved ${TARGET_LABEL}`;
      sel.appendChild(resvOpt);
      seen.add(targetResv.ip);
    }

    if (preferredIp && validIpv4(preferredIp) && !seen.has(preferredIp)) {
      const savedOpt = document.createElement('option');
      savedOpt.value = preferredIp;
      savedOpt.textContent = `${preferredIp} (saved)`;
      sel.appendChild(savedOpt);
      seen.add(preferredIp);
    }

    const customOpt = document.createElement('option');
    customOpt.value = '__custom__';
    customOpt.textContent = 'Custom IP...';
    sel.appendChild(customOpt);

    const pick = matchedTargetIp
      || (preferredIp && validIpv4(preferredIp) ? preferredIp : '')
      || (targetResv?.ip && validIpv4(targetResv.ip) ? targetResv.ip : '')
      || ((connected || []).find((c) => c.ip)?.ip || '');
    if (!pick) {
      const noneOpt = document.createElement('option');
      noneOpt.value = '';
      noneOpt.textContent = '-- No target connected --';
      sel.insertBefore(noneOpt, customOpt);
    }
    sel.value = pick;
    $('target-ip-custom').classList.add('hidden');
  }

  function renderClientsList() {
    const box = $('clients-list');
    if (!box) return;
    const byMac = new Map();
    for (const r of savedReservations || []) {
      const mac = (r.mac || '').toUpperCase();
      if (!mac) continue;
      byMac.set(mac, { mac, ip: r.ip || '', profile: r.profile || 'target', name: r.name || '', connected: false });
    }
    for (const c of connectedClients || []) {
      const mac = (c.mac || '').toUpperCase();
      if (!mac) continue;
      const existing = byMac.get(mac);
      if (existing) {
        existing.connected = true;
        if (c.ip) existing.ip = c.ip;
      } else {
        byMac.set(mac, { mac, ip: c.ip || '', profile: 'phone', name: '', connected: true });
      }
    }
    const list = [...byMac.values()];
    if (list.length === 0) {
      box.innerHTML = '<p class="muted hint">No clients detected yet.</p>';
      return;
    }
    box.innerHTML = '';
    for (const item of list) {
      const row = document.createElement('div');
      row.className = 'client-row';
      const info = document.createElement('span');
      info.className = 'ci';
      info.textContent = `${item.ip || 'pending'} (${item.mac})${item.connected ? '' : ' • offline'}`;
      const sel = document.createElement('select');
      for (const [val, lbl] of [['phone', 'Phone'], ['target', TARGET_LABEL], ['dev', 'Dev']]) {
        const o = document.createElement('option');
        o.value = val;
        o.textContent = lbl;
        if (item.profile === val) o.selected = true;
        sel.appendChild(o);
      }
      sel.disabled = !validIpv4(item.ip);
      sel.addEventListener('change', async () => {
        const nextProf = sel.value;
        let nextResv = (savedReservations || []).filter((r) => (r.mac || '').toUpperCase() !== item.mac);
        if (nextProf === 'target') {
          nextResv = nextResv.filter((r) => r.profile !== 'target');
        }
        nextResv.push({
          ip: item.ip,
          mac: item.mac,
          name: item.name || (nextProf === 'target' ? TARGET_LABEL : nextProf === 'phone' ? 'Phone' : 'Dev'),
          profile: nextProf,
        });
        try {
          const aliasVal = ($('target-alias-in').value || '').trim();
          await api('/api/clients', { method: 'PUT', body: JSON.stringify({ clients: nextResv, targetAlias: aliasVal }) });
          savedReservations = nextResv;
          savedTargetAlias = aliasVal;
          populateTargetIpSelect(connectedClients, getSelectedTargetIp() || savedTargetIp);
          renderClientsList();
          setMsg('clients-msg', `Pinned ${item.mac} as ${nextProf}.`, 'ok');
          runAutoProbe();
        } catch (err) {
          setMsg('clients-msg', err.message, 'err');
          renderClientsList();
        }
      });
      row.append(info, sel);
      box.appendChild(row);
    }
  }

  function createLinkRow(label = '', port = '', path = '/', proto = 'http:') {
    const row = document.createElement('div');
    row.className = 'link-row';
    row.dataset.path = path || '/';
    row.dataset.proto = proto === 'https:' ? 'https:' : 'http:';

    const nameIn = document.createElement('input');
    nameIn.type = 'text';
    nameIn.className = 'lk-name';
    nameIn.placeholder = 'Link name';
    nameIn.maxLength = MAX_LINK_LABEL;
    nameIn.value = label;

    const portIn = document.createElement('input');
    portIn.type = 'number';
    portIn.className = 'lk-port';
    portIn.placeholder = 'Port';
    portIn.min = '1';
    portIn.max = '65535';
    portIn.value = port;

    const delBtn = document.createElement('button');
    delBtn.type = 'button';
    delBtn.className = 'ghost lk-del';
    delBtn.textContent = '✕';
    delBtn.setAttribute('aria-label', 'Delete link');
    delBtn.addEventListener('click', () => {
      row.remove();
      updateLinksMeta();
    });

    nameIn.addEventListener('input', updateLinksMeta);
    portIn.addEventListener('input', updateLinksMeta);
    row.append(nameIn, portIn, delBtn);
    return row;
  }

  function hydrateLinksEditor(links) {
    const box = $('links-rows');
    box.innerHTML = '';
    if (!links || links.length === 0) {
      for (const d of DEFAULT_LINK_ENTRIES) {
        box.appendChild(createLinkRow(d.label, d.port, d.path));
      }
      savedTargetIp = '';
      populateTargetIpSelect(connectedClients, '');
      updateLinksMeta();
      return;
    }
    let detectedIp = '';
    for (const l of links) {
      try {
        const u = new URL(l.url);
        if (!detectedIp && validIpv4(u.hostname)) detectedIp = u.hostname;
        const port = u.port || (u.protocol === 'https:' ? '443' : '80');
        const path = `${u.pathname || '/'}${u.search || ''}`;
        box.appendChild(createLinkRow(l.label, port, path, u.protocol));
      } catch {
        box.appendChild(createLinkRow(l.label, '', '/'));
      }
    }
    savedTargetIp = detectedIp;
    populateTargetIpSelect(connectedClients, detectedIp);
    updateLinksMeta();
  }

  function collectLinkEntries() {
    const targetIp = getSelectedTargetIp();
    const rows = [...$('links-rows').querySelectorAll('.link-row')];
    if (rows.length > MAX_LINKS) return { ok: false, err: `Too many links (${rows.length}/${MAX_LINKS}).` };
    if (rows.length > 0 && !validIpv4(targetIp)) {
      return { ok: false, err: `Select or enter a valid ${TARGET_LABEL} IPv4 address.` };
    }
    const links = [];
    for (let i = 0; i < rows.length; i++) {
      const nameIn = rows[i].querySelector('.lk-name');
      const portIn = rows[i].querySelector('.lk-port');
      const label = nameIn.value.trim();
      const portStr = portIn.value.trim();
      const pathRaw = rows[i].dataset.path || '/';
      const path = pathRaw.startsWith('/') ? pathRaw : `/${pathRaw}`;
      const portNum = Number(portStr);
      const nameOk = label.length > 0 && label.length <= MAX_LINK_LABEL;
      const portOk = /^\d+$/.test(portStr) && portNum >= 1 && portNum <= 65535;
      nameIn.classList.toggle('invalid', !nameOk);
      portIn.classList.toggle('invalid', !portOk);
      if (!nameOk) return { ok: false, err: `Row ${i + 1}: name must be 1–${MAX_LINK_LABEL} chars.` };
      if (!portOk) return { ok: false, err: `Row ${i + 1}: port must be 1–65535.` };
      const proto = rows[i].dataset.proto === 'https:' ? 'https:' : 'http:';
      const url = `${proto}//${targetIp}:${portNum}${path}`;
      if (!/^https?:\/\/[^\s<>"']+$/.test(url) || url.length > MAX_LINK_URL) {
        return { ok: false, err: `Row ${i + 1}: URL invalid or exceeds ${MAX_LINK_URL} chars.` };
      }
      links.push({ label, url });
    }
    const bytes = new Blob([JSON.stringify({ links })]).size;
    if (bytes > MAX_JSON_BYTES) return { ok: false, err: `Payload too large (${bytes}/${MAX_JSON_BYTES} B).` };
    return { ok: true, links, meta: `${links.length}/${MAX_LINKS}` };
  }

  function populateSsidSelect(networks, currentSsid) {
    const sel = $('up-ssid-sel');
    const seen = new Set();
    sel.innerHTML = '';
    const emptyOpt = document.createElement('option');
    emptyOpt.value = '';
    emptyOpt.textContent = '-- Select Wi-Fi AP (or Scan) --';
    sel.appendChild(emptyOpt);

    if (currentSsid) {
      const curOpt = document.createElement('option');
      curOpt.value = currentSsid;
      curOpt.textContent = `${currentSsid} (saved)`;
      sel.appendChild(curOpt);
      seen.add(currentSsid);
    }
    for (const n of networks || []) {
      if (!n.ssid || seen.has(n.ssid)) continue;
      seen.add(n.ssid);
      const opt = document.createElement('option');
      opt.value = n.ssid;
      opt.textContent = `${n.ssid} (ch ${n.channel}, ${n.rssi} dBm)`;
      sel.appendChild(opt);
    }
    const customOpt = document.createElement('option');
    customOpt.value = '__custom__';
    customOpt.textContent = 'Custom / hidden SSID...';
    sel.appendChild(customOpt);
    sel.value = currentSsid || '';
    $('up-ssid-custom').classList.add('hidden');
  }

  async function api(path, opts = {}) {
    const headers = Object.assign({ 'Content-Type': 'application/json' }, opts.headers || {});
    if (csrf && opts.method && opts.method !== 'GET') headers['X-CSRF-Token'] = csrf;
    const res = await fetch(path, Object.assign({ credentials: 'same-origin' }, opts, { headers }));
    const data = await res.json().catch(() => ({}));
    if (!res.ok) throw Object.assign(new Error(data.error || `HTTP ${res.status}`), { status: res.status });
    return data;
  }

  function renderStatus(s) {
    lastStatus = s;
    const badge = $('state-badge');
    badge.textContent = s.state;
    badge.className = 'badge ' + (s.state === 'ONLINE_FILTERED' ? 'online' : s.state === 'FAULT_LOCKED' ? 'fault' : 'offline');
    $('st-switch').textContent = s.physicalSwitchOn ? 'ON' : 'OFF (Locked)';
    $('st-mode').textContent = s.firewallMode;
    $('st-clients').textContent = `${s.clients}/${s.maxClients}`;
    $('st-channel').textContent = s.channel;
    $('st-drops').textContent = s.drops;
    const freeK = s.freeHeap ? Math.floor(s.freeHeap / 1024) : null;
    const minK = Math.floor((s.minFreeHeap || 0) / 1024);
    $('st-heap').textContent = freeK !== null ? `${freeK}K/${minK}K` : `${minK}K`;
    const reqHw = s.requireHwSwitch !== false;
    const persistNet = Boolean(s.persistInternet);
    const persistChk = $('opt-persist-net');
    const reqHwChk = $('opt-req-hw-sw');
    const rdnsChk = $('opt-rdns-filter');
    const saverChk = $('opt-oled-saver');
    const trOnlyChk = $('opt-oled-traffic');
    const showAlwChk = $('opt-oled-allowed');
    if (persistChk) persistChk.checked = persistNet;
    if (reqHwChk) reqHwChk.checked = reqHw;
    if (rdnsChk) rdnsChk.checked = Boolean(s.reverseDnsFilter);
    if (saverChk) saverChk.checked = s.oledScreensaver !== false;
    if (trOnlyChk) trOnlyChk.checked = Boolean(s.oledTrafficOnly);
    if (showAlwChk) showAlwChk.checked = Boolean(s.oledShowAllowed);
    const oledOk = s.oledPresent !== false;
    const oledNote = $('oled-missing-note');
    if (oledNote) oledNote.classList.toggle('hidden', oledOk);
    if (saverChk) saverChk.disabled = !oledOk;
    if (trOnlyChk) trOnlyChk.disabled = !oledOk;
    if (showAlwChk) showAlwChk.disabled = !oledOk;
    const stOled = $('st-oled');
    if (stOled) stOled.textContent = oledOk ? 'yes' : 'none';
    const swRow = $('switch-gpio-row');
    const swIn = $('opt-switch-gpio');
    if (swRow) swRow.classList.toggle('hidden', !s.switchConfigurable);
    if (swIn && typeof s.switchGpio === 'number' && document.activeElement !== swIn) {
      swIn.value = String(s.switchGpio);
    }

    $('st-note').textContent = (reqHw && !s.physicalSwitchOn && !s.webInternetOn)
      ? 'Physical BOOT button is latched OFF — press BOOT on the board (or disable hardware button requirement in Options).'
      : s.fault && s.fault !== 'NONE'
        ? `Fault: ${s.fault}`
        : '';
    const nextLabel = s.webInternetOn ? 'Turn OFF' : 'Turn ON';
    $('net-toggle').textContent = nextLabel;
    $('net-toggle').dataset.orig = nextLabel;
    $('net-toggle').disabled = reqHw && !s.physicalSwitchOn && !s.webInternetOn;
    $('fw-mode').value = s.firewallMode;
    syncFilterCardsForMode(s.firewallMode);
    $('portal-mode').value = s.portalMode;
    const trainBtn = $('train-toggle');
    if (trainBtn) {
      const trOn = Boolean(s.trainingMode);
      trainBtn.textContent = trOn ? 'ON (Blocking unmatched)' : 'OFF';
      trainBtn.dataset.orig = trainBtn.textContent;
      trainBtn.className = trOn ? 'warn-on' : 'ghost';
    }
    if (typeof s.passwordRequired === 'boolean') {
      passwordRequired = s.passwordRequired;
      const pwChk = $('pw-req-toggle');
      if (pwChk) pwChk.checked = passwordRequired;
      const lockBtn = $('logout-btn');
      if (lockBtn) lockBtn.classList.toggle('hidden', !passwordRequired);
      const warn = $('pw-warn-banner');
      if (warn) warn.classList.toggle('hidden', passwordRequired);
    }
    if (typeof s.targetAlias === 'string') {
      savedTargetAlias = s.targetAlias;
    }
  }

  function renderLinks(links) {
    const box = $('links-list');
    box.innerHTML = '';
    $('links-empty').classList.toggle('hidden', links.length > 0);
    for (const l of links) {
      if (!/^https?:\/\//.test(l.url || '')) continue;
      const a = document.createElement('a');
      a.href = l.url;
      let key = '';
      try {
        const u = new URL(l.url);
        key = `${u.hostname}:${u.port || (u.protocol === 'https:' ? '443' : '80')}`;
      } catch {}
      const pr = lastProbeMap.get(key) || lastProbeMap.get(l.label);
      if (pr) {
        const dot = document.createElement('span');
        dot.className = 'probe-dot';
        dot.textContent = pr.open ? '🟢' : '⚫';
        a.appendChild(dot);
      }
      a.appendChild(document.createTextNode(`${l.label} — ${l.url}`));
      if (pr) {
        const ms = document.createElement('span');
        ms.className = 'probe-ms';
        ms.textContent = pr.open ? `${pr.latencyMs}ms` : 'closed';
        a.appendChild(ms);
      }
      box.appendChild(a);
    }
  }

  function getBaseDomain(domain) {
    const clean = String(domain || '').toLowerCase().replace(/\.$/, '');
    const parts = clean.split('.').filter(Boolean);
    if (parts.length <= 2) return clean;
    const lastTwo = `${parts[parts.length - 2]}.${parts[parts.length - 1]}`;
    if (MULTI_PART_TLDS.has(lastTwo) && parts.length >= 3) {
      return `${parts[parts.length - 3]}.${lastTwo}`;
    }
    return lastTwo;
  }

  function hasBlockedParent(domain) {
    const clean = String(domain || '').toLowerCase().replace(/\.$/, '');
    const blkSet = new Set((activePolicy?.block?.domains || []).map((d) => String(d).toLowerCase()));
    const parts = clean.split('.').filter(Boolean);
    for (let i = 1; i < parts.length; i++) {
      const parent = parts.slice(i).join('.');
      if (blkSet.has(parent)) return true;
    }
    return false;
  }

  async function quickRuleAction(target, domain) {
    const clean = String(domain || '').toLowerCase().replace(/\.$/, '');
    if (!validDomain(clean)) {
      setMsg('log-action-msg', `Invalid domain: ${clean}`, 'err');
      return;
    }
    const isBlock = target === 'block';
    const curRaw = isBlock ? customBlockText : customAllowText;
    const curList = parseEntryList(curRaw);
    const items = new Set([...curList.domains, ...curList.ips, ...curList.cidrs]);
    items.add(clean);
    if (isBlock) {
      customBlockText = [...items].join('\n');
      customBlockEnabled = true;
    } else {
      customAllowText = [...items].join('\n');
      customAllowEnabled = true;
    }
    renderFilterControls();
    const c = buildCombinedPolicy();
    if (!c.ok) {
      setMsg('log-action-msg', c.errors[0], 'err');
      return;
    }
    setMsg('log-action-msg', `Applying ${isBlock ? 'block' : 'allow'} rule for ${clean}...`);
    try {
      const nextGen = (activePolicy.generation || 0) + 1;
      const bin = compilePolicyBinaryV2(nextGen, c.policy.block, c.policy.allow);
      const res = await fetch('/api/policy', {
        method: 'PUT',
        credentials: 'same-origin',
        headers: { 'Content-Type': 'application/octet-stream', 'X-CSRF-Token': csrf },
        body: bin,
      });
      const r = await res.json().catch(() => ({}));
      if (!res.ok) throw new Error(r.error || `HTTP ${res.status}`);
      const fresh = await fetchActivePolicy();
      hydrateListsFromActivePolicy(fresh);
      renderDnsLogList();
      await refreshPublic();
      setMsg('log-action-msg', `Added "${clean}" to ${isBlock ? 'Blocklist' : 'Allow / Exceptions'} (gen ${r.generation}).`, 'ok');
    } catch (err) {
      setMsg('log-action-msg', err.message, 'err');
    }
  }

  function actionBtn(label, cls, onClick) {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = cls;
    b.textContent = label;
    b.addEventListener('click', (ev) => {
      ev.stopPropagation();
      onClick();
    });
    return b;
  }

  function renderDnsLogList() {
    const box = $('dns-log-list');
    if (!box) return;
    box.innerHTML = '';
    if (!lastDnsEntries.length) {
      const p = document.createElement('p');
      p.className = 'muted hint';
      p.style.padding = '8px';
      p.textContent = '(no DNS events recorded yet)';
      box.appendChild(p);
      return;
    }
    for (let i = 0; i < lastDnsEntries.length; i++) {
      const e = lastDnsEntries[i];
      const key = `${i}:${e.t}:${e.domain}`;
      const wrap = document.createElement('div');
      wrap.className = 'log-entry' + (selectedDnsKey === key ? ' sel' : '');

      const row = document.createElement('button');
      row.type = 'button';
      row.className = 'log-row';
      const ts = document.createElement('span');
      ts.className = 'log-ts';
      ts.textContent = `[${e.t}s]`;
      const tag = document.createElement('span');
      tag.className = `log-tag ${e.action}`;
      tag.textContent = e.action === 'train_blocked' ? 'TRAIN'
        : e.action === 'domain_blocked' ? 'DOMAIN'
        : e.action === 'exception' ? 'EXC'
        : e.action.toUpperCase();
      const dom = document.createElement('span');
      dom.className = 'log-dom';
      dom.textContent = e.domain;
      row.append(ts, tag, dom);
      row.addEventListener('click', () => {
        selectedDnsKey = selectedDnsKey === key ? '' : key;
        renderDnsLogList();
      });
      wrap.appendChild(row);

      if (selectedDnsKey === key && validDomain(e.domain)) {
        const actions = document.createElement('div');
        actions.className = 'log-actions';
        const base = getBaseDomain(e.domain);
        const isSub = base !== e.domain;
        const parentBlocked = isSub && hasBlockedParent(e.domain);

        if (parentBlocked) {
          actions.appendChild(actionBtn(`Allow subdomain (${e.domain})`, 'btn-alw', () => quickRuleAction('allow', e.domain)));
        } else if (isSub) {
          actions.appendChild(actionBtn(`Block domain (${base})`, 'btn-blk', () => quickRuleAction('block', base)));
          actions.appendChild(actionBtn(`Block subdomain (${e.domain})`, 'btn-blk', () => quickRuleAction('block', e.domain)));
          actions.appendChild(actionBtn(`Allow domain (${base})`, 'btn-alw', () => quickRuleAction('allow', base)));
          actions.appendChild(actionBtn(`Allow subdomain (${e.domain})`, 'btn-alw', () => quickRuleAction('allow', e.domain)));
        } else {
          actions.appendChild(actionBtn(`Block domain (${base})`, 'btn-blk', () => quickRuleAction('block', base)));
          actions.appendChild(actionBtn(`Allow domain (${base})`, 'btn-alw', () => quickRuleAction('allow', base)));
        }
        wrap.appendChild(actions);
      }
      box.appendChild(wrap);
    }
  }

  async function refreshLogView() {
    if (!csrf) return;
    const d = await api('/api/log');
    const r = d.dropReasons || {};
    $('drop-summary').textContent =
      `Drops: ${d.totalDrops || 0} (gate:${r.gateClosed || 0} blk:${r.blocklist || 0} alw:${r.allowlist || 0} priv:${r.privateDst || 0} dot:${r.dotDoq || 0} dns:${r.dnsPolicy || 0} v6:${r.nonIpv4 || 0}) | DNS seen: ${d.dnsTotalSeen || 0}`;
    lastDnsEntries = d.dns || [];
    renderDnsLogList();
  }

  function updateLinksMeta() {
    const v = collectLinkEntries();
    const count = $('links-rows').querySelectorAll('.link-row').length;
    $('add-link-btn').disabled = count >= MAX_LINKS;
    $('links-meta').textContent = v.meta || `${count}/${MAX_LINKS}`;
    if (!v.ok) setMsg('links-msg', v.err, 'err');
    else setMsg('links-msg', '');
  }

  async function refreshPublic() {
    const [st, lk] = await Promise.all([api('/api/status'), api('/api/links')]);
    renderStatus(st);
    renderLinks(lk.links || []);
    if (csrf) {
      hydrateLinksEditor(lk.links || []);
    }
  }

  async function refreshConnectedClients() {
    const res = await api('/api/clients');
    connectedClients = res.connected || [];
    savedReservations = res.clients || [];
    if (typeof res.targetAlias === 'string') {
      savedTargetAlias = res.targetAlias;
      $('target-alias-in').value = savedTargetAlias;
    }
    const cur = getSelectedTargetIp() || savedTargetIp;
    populateTargetIpSelect(connectedClients, cur);
    renderClientsList();
    updateLinksMeta();
  }

  function stopProbePolling() {
    if (probeTimer) {
      clearTimeout(probeTimer);
      probeTimer = null;
    }
  }

  function hasTargetIpConfigured() {
    const resv = findSavedTargetReservation();
    if (!resv) return false;
    const mac = (resv.mac || '').toUpperCase();
    const live = (connectedClients || []).find((c) => (c.mac || '').toUpperCase() === mac && c.ip);
    return Boolean(live?.ip || (resv.ip && validIpv4(resv.ip)));
  }

  async function runAutoProbe() {
    stopProbePolling();
    if (!csrf || probeInFlight || !hasTargetIpConfigured()) {
      $('probe-status').textContent = '';
      return;
    }
    probeInFlight = true;
    $('probe-status').textContent = 'Checking...';
    let openCount = 0;
    try {
      const r = await api('/api/links/probe', { method: 'POST', body: '{}' });
      lastProbeMap.clear();
      for (const it of r.results || []) {
        if (it.open) openCount++;
        lastProbeMap.set(`${it.host}:${it.port}`, it);
        lastProbeMap.set(it.label, it);
      }
      const lk = await api('/api/links');
      renderLinks(lk.links || []);
    } catch {
      /* Ignore transient error and retry if still logged in */
    } finally {
      probeInFlight = false;
    }
    if (!csrf || !hasTargetIpConfigured()) {
      $('probe-status').textContent = '';
      return;
    }
    if (openCount > 0) {
      $('probe-status').textContent = `${openCount} online`;
    } else {
      $('probe-status').textContent = 'Retrying in 10s...';
      probeTimer = setTimeout(runAutoProbe, 10000);
    }
  }

  function decodePolicy(buf) {
    return decodePolicyBinaryV2(buf, { magic: POLICY_MAGIC });
  }

  async function fetchActivePolicy() {
    try {
      const res = await fetch('/api/policy?format=bin', { credentials: 'same-origin' });
      const ct = res.headers.get('content-type') || '';
      if (res.ok && ct.includes('octet-stream')) {
        return decodePolicy(await res.arrayBuffer());
      }
    } catch {
      /* Fall back to JSON snapshot below */
    }
    const pol = await api('/api/policy');
    if (pol && pol.truncated) {
      setMsg('policy-msg', 'Warning: JSON policy snapshot truncated (>256 domains or >64 IPs/CIDRs). Avoid overwriting.', 'err');
    }
    return pol;
  }

  async function loadAdmin() {
    const [up, pol, cl] = await Promise.all([api('/api/upstream'), fetchActivePolicy(), api('/api/clients')]);
    connectedClients = cl.connected || [];
    savedReservations = cl.clients || [];
    if (typeof cl.targetAlias === 'string') {
      savedTargetAlias = cl.targetAlias;
    }
    $('target-alias-in').value = savedTargetAlias;
    renderClientsList();
    populateSsidSelect([], up.ssid || '');
    $('up-psk').value = '';
    hydrateListsFromActivePolicy(pol);
    $('login-card').classList.add('hidden');
    $('admin-panel').classList.remove('hidden');
    $('net-toggle').classList.remove('hidden');
    await refreshPublic();
    runAutoProbe();
  }

  $('blk-select').addEventListener('change', syncAllFilterEditors);
  $('exc-select').addEventListener('change', syncAllFilterEditors);
  $('alw-select').addEventListener('change', syncAllFilterEditors);
  function bindCustomFilterEditor(selectId, editorId, onCustomInput) {
    $(editorId).addEventListener('input', () => {
      if ($(selectId).value !== 'custom') return;
      onCustomInput($(editorId).value);
      updatePolicyMeta();
    });
  }
  bindCustomFilterEditor('blk-select', 'blk-editor', (val) => {
    customBlockText = val;
    if (customBlockText.trim() && !customBlockEnabled) {
      customBlockEnabled = true;
      renderChecksGroup('blk-checks', BLOCK_PRESETS, enabledBlockPresets, 'Custom List', customBlockEnabled, (v) => { customBlockEnabled = v; });
    }
  });
  const onAllowCustomInput = (val) => {
    customAllowText = val;
    if (customAllowText.trim() && !customAllowEnabled) {
      customAllowEnabled = true;
      renderChecksGroup('exc-checks', ALLOW_PRESETS, enabledAllowPresets, 'Custom Exceptions', customAllowEnabled, (v) => { customAllowEnabled = v; });
      renderChecksGroup('alw-checks', ALLOW_PRESETS, enabledAllowPresets, 'Custom Whitelist', customAllowEnabled, (v) => { customAllowEnabled = v; });
    }
  };
  bindCustomFilterEditor('exc-select', 'exc-editor', onAllowCustomInput);
  bindCustomFilterEditor('alw-select', 'alw-editor', onAllowCustomInput);
  $('add-link-btn').addEventListener('click', () => {
    const box = $('links-rows');
    if (box.querySelectorAll('.link-row').length >= MAX_LINKS) return;
    const row = createLinkRow('', '', '/');
    box.appendChild(row);
    row.querySelector('.lk-name').focus();
    updateLinksMeta();
  });
  $('target-ip-sel').addEventListener('change', (e) => {
    $('target-ip-custom').classList.toggle('hidden', e.target.value !== '__custom__');
    updateLinksMeta();
  });
  $('target-ip-custom').addEventListener('input', updateLinksMeta);
  $('refresh-clients-btn').addEventListener('click', async () => {
    const btn = $('refresh-clients-btn');
    setBusy(btn, true, '...');
    try {
      await refreshConnectedClients();
      setMsg('links-msg', `${connectedClients.length} device(s) connected.`, 'ok');
    } catch (err) {
      setMsg('links-msg', err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  });
  $('up-ssid-sel').addEventListener('change', (e) => {
    $('up-ssid-custom').classList.toggle('hidden', e.target.value !== '__custom__');
  });
  $('up-clear-psk').addEventListener('change', (e) => {
    $('up-psk').disabled = e.target.checked;
    if (e.target.checked) $('up-psk').value = '';
  });

  $('login-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const pw = $('login-pw').value;
    if (!pw) return setMsg('login-msg', 'Enter the admin password.', 'err');
    const btn = $('login-btn');
    setBusy(btn, true, 'Signing in...');
    setMsg('login-msg', '');
    try {
      const r = await api('/api/auth/login', { method: 'POST', body: JSON.stringify({ password: pw }) });
      csrf = r.csrfToken || '';
      $('login-pw').value = '';
      await loadAdmin();
    } catch (err) {
      setMsg('login-msg', err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  });

  $('logout-btn').addEventListener('click', async () => {
    await api('/api/auth/logout', { method: 'POST', body: '{}' }).catch(() => {});
    csrf = '';
    stopProbePolling();
    lastProbeMap.clear();
    $('probe-status').textContent = '';
    $('admin-panel').classList.add('hidden');
    $('net-toggle').classList.add('hidden');
    $('login-card').classList.remove('hidden');
    setMsg('login-msg', 'Locked.', 'ok');
  });

  $('log-refresh-btn').addEventListener('click', () => {
    setMsg('log-action-msg', '');
    refreshLogView().catch((err) => setMsg('log-action-msg', err.message, 'err'));
  });
  $('log-clear-btn').addEventListener('click', async () => {
    try {
      await api('/api/log/clear', { method: 'POST', body: '{}' });
      selectedDnsKey = '';
      setMsg('log-action-msg', '');
      await refreshLogView();
      await refreshPublic();
    } catch (err) {
      setMsg('log-action-msg', err.message, 'err');
    }
  });
  $('train-toggle').addEventListener('click', async () => {
    const btn = $('train-toggle');
    setBusy(btn, true);
    try {
      const next = !(lastStatus && lastStatus.trainingMode);
      await api('/api/training', { method: 'POST', body: JSON.stringify({ enabled: next }) });
      await refreshPublic();
      setMsg('ctrl-msg', next ? `Training Mode ON — unmatched ${TARGET_LABEL} DNS queries are blocked & logged.` : 'Training Mode OFF.', 'ok');
    } catch (err) {
      setMsg('ctrl-msg', err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  });
  $('log-details').addEventListener('toggle', (e) => {
    if (e.target.open && csrf) refreshLogView().catch(() => {});
  });

  $('net-toggle').addEventListener('click', async () => {
    const btn = $('net-toggle');
    setBusy(btn, true);
    try {
      const next = !(lastStatus && lastStatus.webInternetOn);
      await api('/api/internet', { method: 'POST', body: JSON.stringify({ enabled: next }) });
      await refreshPublic();
      setMsg('ctrl-msg', next ? 'Internet uplink requested.' : 'Internet switched OFF (hard-off).', 'ok');
    } catch (err) {
      setMsg('ctrl-msg', err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  });

  $('fw-mode').addEventListener('change', async (e) => {
    try {
      await api('/api/mode', { method: 'POST', body: JSON.stringify({ mode: e.target.value }) });
      await refreshPublic();
      setMsg('ctrl-msg', `Firewall mode set to ${e.target.value}.`, 'ok');
    } catch (err) {
      setMsg('ctrl-msg', err.message, 'err');
    }
  });

  $('portal-mode').addEventListener('change', async (e) => {
    try {
      await api('/api/portal', { method: 'POST', body: JSON.stringify({ mode: e.target.value }) });
      await refreshPublic();
      setMsg('ctrl-msg', `Portal mode set to ${e.target.value}.`, 'ok');
    } catch (err) {
      setMsg('ctrl-msg', err.message, 'err');
    }
  });

  $('opt-persist-net').addEventListener('change', async (e) => {
    const want = Boolean(e.target.checked);
    e.target.disabled = true;
    try {
      await api('/api/options', { method: 'POST', body: JSON.stringify({ persistInternet: want }) });
      await refreshPublic();
      setMsg('ctrl-msg', want ? 'Internet state will persist across reboots.' : 'Reboot persistence disabled (fail-closed offline boot).', 'ok');
    } catch (err) {
      e.target.checked = !want;
      setMsg('ctrl-msg', err.message, 'err');
    } finally {
      e.target.disabled = false;
    }
  });

  $('opt-req-hw-sw').addEventListener('change', async (e) => {
    const want = Boolean(e.target.checked);
    e.target.disabled = true;
    try {
      await api('/api/options', { method: 'POST', body: JSON.stringify({ requireHwSwitch: want }) });
      await refreshPublic();
      setMsg('ctrl-msg', want ? 'Hardware button required to enable internet.' : 'Web UI can now toggle internet directly.', 'ok');
    } catch (err) {
      e.target.checked = !want;
      setMsg('ctrl-msg', err.message, 'err');
    } finally {
      e.target.disabled = false;
    }
  });

  $('opt-rdns-filter').addEventListener('change', async (e) => {
    const want = Boolean(e.target.checked);
    e.target.disabled = true;
    try {
      await api('/api/options', { method: 'POST', body: JSON.stringify({ reverseDnsFilter: want }) });
      await refreshPublic();
      setMsg('policy-msg', want ? 'Reverse-DNS raw-IP PTR check enabled.' : 'Reverse-DNS raw-IP PTR check disabled.', 'ok');
    } catch (err) {
      e.target.checked = !want;
      setMsg('policy-msg', err.message, 'err');
    } finally {
      e.target.disabled = false;
    }
  });

  function bindBoolOption(id, key, onMsg, offMsg) {
    const el = $(id);
    if (!el) return;
    el.addEventListener('change', async (e) => {
      const want = Boolean(e.target.checked);
      e.target.disabled = true;
      try {
        await api('/api/options', { method: 'POST', body: JSON.stringify({ [key]: want }) });
        await refreshPublic();
        setMsg('ctrl-msg', want ? onMsg : offMsg, 'ok');
      } catch (err) {
        e.target.checked = !want;
        setMsg('ctrl-msg', err.message, 'err');
      } finally {
        e.target.disabled = false;
      }
    });
  }
  bindBoolOption('opt-oled-saver', 'oledScreensaver', 'OLED screensaver enabled.', 'OLED screensaver disabled.');
  bindBoolOption('opt-oled-traffic', 'oledTrafficOnly', 'OLED set to 5-line traffic only.', 'OLED status lines restored.');
  bindBoolOption('opt-oled-allowed', 'oledShowAllowed', 'OLED now shows allowed traffic (A:).', 'OLED allowed traffic hidden.');

  const swSaveBtn = $('opt-switch-gpio-save');
  if (swSaveBtn) {
    swSaveBtn.addEventListener('click', async () => {
      const raw = String($('opt-switch-gpio')?.value ?? '').trim();
      const val = /^\d+$/.test(raw) ? Number(raw) : NaN;
      if (!Number.isInteger(val) || val < 0 || val > 48) {
        return setMsg('ctrl-msg', 'Enter a valid GPIO number (0–48).', 'err');
      }
      swSaveBtn.disabled = true;
      try {
        await api('/api/options', { method: 'POST', body: JSON.stringify({ switchGpio: val }) });
        await refreshPublic();
        setMsg('ctrl-msg', `Button GPIO updated to GPIO ${val}.`, 'ok');
      } catch (err) {
        setMsg('ctrl-msg', err.message, 'err');
      } finally {
        swSaveBtn.disabled = false;
      }
    });
  }

  $('scan-btn').addEventListener('click', async () => {
    const btn = $('scan-btn');
    setBusy(btn, true, 'Scanning...');
    setMsg('upstream-msg', '');
    try {
      const cur = $('up-ssid-sel').value === '__custom__' ? $('up-ssid-custom').value.trim() : $('up-ssid-sel').value;
      const r = await api('/api/upstream/scan', { method: 'POST', body: '{}' });
      populateSsidSelect(r.networks || [], cur);
      setMsg('upstream-msg', `Found ${(r.networks || []).length} network(s).`, 'ok');
    } catch (err) {
      setMsg('upstream-msg', err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  });

  $('upstream-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const selVal = $('up-ssid-sel').value;
    const ssid = (selVal === '__custom__' ? $('up-ssid-custom').value : selVal).trim();
    const clearPsk = $('up-clear-psk').checked;
    const psk = clearPsk ? '' : $('up-psk').value;
    if (ssid.length > 32) return setMsg('upstream-msg', 'SSID must be 32 characters or fewer.', 'err');
    if (!clearPsk && psk.length > 0 && (psk.length < 8 || psk.length > 63)) {
      return setMsg('upstream-msg', 'Password must be empty or 8–63 characters.', 'err');
    }
    const btn = $('up-save');
    setBusy(btn, true, 'Saving...');
    try {
      await api('/api/upstream', { method: 'PUT', body: JSON.stringify({ ssid, psk, clearPsk }) });
      $('up-psk').value = '';
      $('up-clear-psk').checked = false;
      $('up-psk').disabled = false;
      setMsg('upstream-msg', ssid ? `Saved upstream AP "${ssid}".` : 'Upstream AP cleared.', 'ok');
      await refreshPublic();
    } catch (err) {
      setMsg('upstream-msg', err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  });

  $('save-links').addEventListener('click', async () => {
    const v = collectLinkEntries();
    if (!v.ok) return setMsg('links-msg', v.err, 'err');
    const selected = getSelectedTargetOption();
    const aliasVal = ($('target-alias-in').value || '').trim();
    const btn = $('save-links');
    setBusy(btn, true, 'Saving...');
    try {
      let savedNote = '';
      let nextResv = [...(savedReservations || [])];
      let clientsDirty = aliasVal !== savedTargetAlias;
      if (selected.mac && validIpv4(selected.ip)) {
        nextResv = nextResv.filter((r) => r.profile !== 'target' && r.ip !== selected.ip && (r.mac || '').toUpperCase() !== selected.mac.toUpperCase());
        nextResv.push({ ip: selected.ip, mac: selected.mac.toUpperCase(), name: TARGET_LABEL, profile: 'target' });
        clientsDirty = true;
        savedNote = ` + pinned ${TARGET_LABEL} (${selected.mac})`;
      }
      if (clientsDirty) {
        await api('/api/clients', { method: 'PUT', body: JSON.stringify({ clients: nextResv, targetAlias: aliasVal }) });
        savedReservations = nextResv;
        savedTargetAlias = aliasVal;
        renderClientsList();
      }
      await api('/api/links', { method: 'PUT', body: JSON.stringify({ links: v.links }) });
      await refreshPublic();
      setMsg('links-msg', `Saved ${v.links.length} link(s)${savedNote}.`, 'ok');
      runAutoProbe();
    } catch (err) {
      setMsg('links-msg', err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  });

  function encodePolicy(generation, block, allow) {
    return compilePolicyBinaryV2({ generation, block, allow, magic: POLICY_MAGIC, slotSize: POLICY_SLOT_SIZE });
  }

  async function applyPolicyFromBtn(btn, msgId) {
    const c = buildCombinedPolicy();
    if (!c.ok) return setMsg(msgId, c.errors[0], 'err');
    const total =
      c.policy.block.domains.length + c.policy.block.ips.length + c.policy.block.cidrs.length +
      c.policy.allow.domains.length + c.policy.allow.ips.length + c.policy.allow.cidrs.length;
    if (total === 0 && !confirm('Apply an EMPTY policy (blocks nothing in blocklist mode / blocks everything in allowlist mode)?')) {
      return;
    }
    setBusy(btn, true, 'Compiling...');
    try {
      const nextGen = (activePolicy.generation || 0) + 1;
      const bin = encodePolicy(nextGen, c.policy.block, c.policy.allow);
      btn.textContent = `Uploading ${(bin.length / 1024).toFixed(1)}K...`;
      const res = await fetch('/api/policy', {
        method: 'PUT',
        credentials: 'same-origin',
        headers: {
          'Content-Type': 'application/octet-stream',
          'X-CSRF-Token': csrf,
        },
        body: bin,
      });
      const r = await res.json().catch(() => ({}));
      if (!res.ok) throw new Error(r.error || `HTTP ${res.status}`);
      const fresh = await fetchActivePolicy();
      hydrateListsFromActivePolicy(fresh);
      setMsg(msgId, `Applied atomically (gen ${r.generation}, ${bin.length} B binary v2).`, 'ok');
    } catch (err) {
      setMsg(msgId, err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  }

  $('save-policy').addEventListener('click', () => applyPolicyFromBtn($('save-policy'), 'policy-msg'));
  $('save-policy-alw').addEventListener('click', () => applyPolicyFromBtn($('save-policy-alw'), 'policy-msg-alw'));

  function downloadFile(filename, content, mime) {
    const blob = new Blob([content], { type: mime });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  }

  function exportPolicyJson(msgId) {
    const c = buildCombinedPolicy();
    if (!c.ok) return setMsg(msgId, c.errors[0], 'err');
    const payload = {
      block: c.policy.block,
      allow: c.policy.allow,
      meta: { mode: $('fw-mode').value, generation: activePolicy.generation || 0, exportedAt: new Date().toISOString() },
    };
    downloadFile(`${PROFILE_SLUG}-policy.json`, `${JSON.stringify(payload, null, 2)}\n`, 'application/json');
    setMsg(msgId, `Exported ${PROFILE_SLUG}-policy.json.`, 'ok');
  }

  function exportPolicyTxt(msgId) {
    const c = buildCombinedPolicy();
    if (!c.ok) return setMsg(msgId, c.errors[0], 'err');
    const isAllow = $('fw-mode').value === 'allowlist';
    const sec = isAllow ? c.policy.allow : c.policy.block;
    const lines = [`# ${PROFILE_TITLE} export`, ...formatSection(sec)];
    downloadFile(isAllow ? `${PROFILE_SLUG}-allowlist.txt` : `${PROFILE_SLUG}-blocklist.txt`, `${lines.join('\n')}\n`, 'text/plain');
    setMsg(msgId, 'Exported text list.', 'ok');
  }

  async function copyPolicyTxt(msgId) {
    const c = buildCombinedPolicy();
    if (!c.ok) return setMsg(msgId, c.errors[0], 'err');
    const sec = $('fw-mode').value === 'allowlist' ? c.policy.allow : c.policy.block;
    const text = formatSection(sec).join('\n');
    try {
      await navigator.clipboard.writeText(text);
      setMsg(msgId, `Copied ${formatSection(sec).length} entries.`, 'ok');
    } catch {
      setMsg(msgId, 'Clipboard unavailable in this browser.', 'err');
    }
  }

  $('exp-json-btn').addEventListener('click', () => exportPolicyJson('policy-msg'));
  $('exp-json-btn-alw').addEventListener('click', () => exportPolicyJson('policy-msg-alw'));
  $('exp-txt-btn').addEventListener('click', () => exportPolicyTxt('policy-msg'));
  $('exp-txt-btn-alw').addEventListener('click', () => exportPolicyTxt('policy-msg-alw'));
  $('exp-copy-btn').addEventListener('click', () => copyPolicyTxt('policy-msg'));
  $('imp-policy-btn').addEventListener('click', () => $('imp-policy-file').click());
  $('imp-policy-btn-alw').addEventListener('click', () => $('imp-policy-file').click());
  $('imp-policy-file').addEventListener('change', async (e) => {
    const file = e.target.files?.[0];
    e.target.value = '';
    if (!file) return;
    const msgId = $('fw-mode').value === 'allowlist' ? 'policy-msg-alw' : 'policy-msg';
    try {
      const text = await file.text();
      if (file.name.toLowerCase().endsWith('.json') || text.trim().startsWith('{')) {
        const parsed = JSON.parse(text);
        if (!parsed || typeof parsed !== 'object' || (!parsed.block && !parsed.allow)) {
          return setMsg(msgId, 'Import error: JSON must contain "block" or "allow" object.', 'err');
        }
        const validateSec = (name, sec) => {
          if (sec === undefined || sec === null) return { domains: [], ips: [], cidrs: [] };
          if (typeof sec !== 'object' || Array.isArray(sec)) throw new Error(`${name} must be an object`);
          const domains = Array.isArray(sec.domains) ? sec.domains : [];
          const ips = Array.isArray(sec.ips) ? sec.ips : [];
          const cidrs = Array.isArray(sec.cidrs) ? sec.cidrs : [];
          for (const d of domains) if (typeof d !== 'string') throw new Error(`Invalid domain in ${name}`);
          for (const ip of ips) if (typeof ip !== 'string' || !validIpv4(ip)) throw new Error(`Invalid IP "${ip}" in ${name}`);
          for (const c of cidrs) if (typeof c !== 'string' || !validCidr(c)) throw new Error(`Invalid CIDR "${c}" in ${name}`);
          return { domains, ips, cidrs };
        };
        const blk = validateSec('block', parsed.block);
        const alw = validateSec('allow', parsed.allow);
        hydrateListsFromActivePolicy({ generation: activePolicy.generation, block: blk, allow: alw });
        setMsg(msgId, `Imported JSON from ${file.name}. Tap Apply to save.`, 'ok');
        return;
      }
      const entries = parseEntryList(text);
      if (entries.errors.length > 0) {
        return setMsg(msgId, `Import error: ${entries.errors[0]}`, 'err');
      }
      const lines = [...entries.domains, ...entries.ips, ...entries.cidrs];
      if ($('fw-mode').value === 'allowlist') {
        customAllowText = lines.join('\n');
        customAllowEnabled = lines.length > 0;
      } else {
        customBlockText = lines.join('\n');
        customBlockEnabled = lines.length > 0;
      }
      renderFilterControls();
      setMsg(msgId, `Imported ${lines.length} entries from ${file.name}. Tap Apply to save.`, 'ok');
    } catch (err) {
      setMsg(msgId, `Import failed: ${err.message}`, 'err');
    }
  });

  $('pw-req-toggle').addEventListener('change', async (e) => {
    const want = Boolean(e.target.checked);
    e.target.disabled = true;
    try {
      const r = await api('/api/auth/password', {
        method: 'POST',
        body: JSON.stringify({ requirePassword: want }),
      });
      passwordRequired = Boolean(r.passwordRequired);
      $('logout-btn').classList.toggle('hidden', !passwordRequired);
      const warn = $('pw-warn-banner');
      if (warn) warn.classList.toggle('hidden', passwordRequired);
      setMsg('pw-msg', passwordRequired ? 'Admin password required.' : 'Admin password disabled (auto-unlock enabled).', 'ok');
    } catch (err) {
      e.target.checked = passwordRequired;
      setMsg('pw-msg', err.message, 'err');
    } finally {
      e.target.disabled = false;
    }
  });

  $('pw-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const currentPassword = $('pw-cur').value;
    const newPassword = $('pw-new').value;
    const confirmPassword = $('pw-confirm').value;
    if (!currentPassword) return setMsg('pw-msg', 'Enter your current password.', 'err');
    if (newPassword.length < 4 || newPassword.length > 64) {
      return setMsg('pw-msg', 'New password must be 4–64 characters.', 'err');
    }
    if (newPassword !== confirmPassword) {
      return setMsg('pw-msg', 'New passwords do not match.', 'err');
    }
    const btn = $('pw-save');
    setBusy(btn, true, 'Saving...');
    setMsg('pw-msg', '');
    try {
      await api('/api/auth/password', {
        method: 'POST',
        body: JSON.stringify({ currentPassword, newPassword }),
      });
      $('pw-cur').value = '';
      $('pw-new').value = '';
      $('pw-confirm').value = '';
      setMsg('pw-msg', 'Password updated. Other sessions signed out.', 'ok');
    } catch (err) {
      setMsg('pw-msg', err.message, 'err');
    } finally {
      setBusy(btn, false);
    }
  });

  async function restoreSessionOnLoad() {
    try {
      const s = await api('/api/auth/session');
      if (s && typeof s.passwordRequired === 'boolean') {
        passwordRequired = s.passwordRequired;
        $('pw-req-toggle').checked = passwordRequired;
        $('logout-btn').classList.toggle('hidden', !passwordRequired);
      }
      if (s && s.authenticated && s.csrfToken) {
        csrf = s.csrfToken;
        await loadAdmin();
      } else if (!passwordRequired) {
        const loginRes = await api('/api/auth/login', { method: 'POST', body: JSON.stringify({ password: '' }) });
        if (loginRes && loginRes.csrfToken) {
          csrf = loginRes.csrfToken;
          await loadAdmin();
        }
      }
    } catch {
      /* Stay signed out silently */
    }
  }

  refreshPublic()
    .then(() => restoreSessionOnLoad())
    .catch((err) => {
      $('st-note').textContent = `Status error: ${err.message}`;
    });
})();
