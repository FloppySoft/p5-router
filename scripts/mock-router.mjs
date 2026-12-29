#!/usr/bin/env node
import { randomBytes, timingSafeEqual } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { resolve } from 'node:path';
import { compilePolicy } from './compile-policy.mjs';
import { POLICY_CODEC_SLOT_SIZE, decodePolicyBinaryV2 } from './policy-codec.mjs';
import { loadProfileMeta, renderUiHtml, resolveProfilePolicySettings } from './ui-profile-helper.mjs';

const PROBE_PATHS = new Set([
  '/generate_204',
  '/gen_204',
  '/hotspot-detect.html',
  '/canonical.html',
  '/ncsi.txt',
  '/connecttest.txt',
]);

function safeEq(a, b) {
  const ba = Buffer.from(String(a || ''));
  const bb = Buffer.from(String(b || ''));
  return ba.length > 0 && ba.length === bb.length && timingSafeEqual(ba, bb);
}

function isAllowedHost(host, allowedHosts) {
  if (!host) return false;
  const h = host.toLowerCase();
  return allowedHosts.has(h) || allowedHosts.has(`${h}:80`);
}

function parseCookies(header) {
  const out = {};
  for (const part of String(header || '').split(';')) {
    const idx = part.indexOf('=');
    if (idx > 0) out[part.slice(0, idx).trim()] = part.slice(idx + 1).trim();
  }
  return out;
}

function readRawBody(req, maxBytes = POLICY_CODEC_SLOT_SIZE) {
  return new Promise((resolveBody, reject) => {
    const chunks = [];
    let len = 0;
    let tooLarge = false;
    req.on('data', (c) => {
      len += c.length;
      if (len > maxBytes) {
        tooLarge = true;
        chunks.length = 0;
        return;
      }
      if (!tooLarge) chunks.push(c);
    });
    req.on('end', () => {
      if (tooLarge) reject(new Error('Body too large'));
      else resolveBody(Buffer.concat(chunks));
    });
    req.on('error', reject);
  });
}

function readJsonBody(req) {
  return readRawBody(req, 32768).then((buf) => {
    try {
      return buf.length ? JSON.parse(buf.toString('utf8')) : {};
    } catch {
      throw new Error('Invalid JSON');
    }
  });
}

function sendJson(res, status, obj, extraHeaders = {}) {
  const body = JSON.stringify(obj);
  res.writeHead(status, {
    'Content-Type': 'application/json',
    'Cache-Control': 'no-store',
    ...extraHeaders,
  });
  res.end(body);
}

export function createMockRouter({
  port = Number(process.env.MOCK_PORT || 8088),
  adminPassword = process.env.MOCK_ADMIN_PASSWORD || 'admin1234',
  switchConfigurable = false,
  oledPresent = true,
  switchGpio = 9,
} = {}) {
  const root = process.cwd();
  const { paths, uiMeta, presets } = loadProfileMeta(root);
  const { magic: policyMagic, slotSize: policySlotSize } = resolveProfilePolicySettings(uiMeta);
  const adminHost = String(uiMeta.adminHostname || 'airtrap.local').toLowerCase();
  const { starterBlockPath, starterAllowPath } = paths;
  const html = readFileSync(resolve(root, 'web/index.html'), 'utf8');
  const css = readFileSync(resolve(root, 'web/style.css'), 'utf8');
  const js = readFileSync(resolve(root, 'web/app.js'), 'utf8');
  let currentAdminPassword = adminPassword;
  const bundledHtml = renderUiHtml({ html, css, js, uiMeta, presets });

  const state = {
    state: 'OFFLINE_LOCAL',
    fault: 'NONE',
    physicalSwitchOn: false,
    webInternetOn: false,
    passwordRequired: true,
    hasPassword: Boolean(adminPassword),
    loginFails: 0,
    loginLockUntil: 0,
    firewallMode: 'blocklist',
    portalMode: 'auto-popup',
    clients: 2,
    maxClients: 4,
    channel: 6,
    drops: 0,
    minFreeHeap: 102400,
    persistInternet: false,
    requireHwSwitch: true,
    switchConfigurable: Boolean(switchConfigurable),
    switchGpio,
    reverseDnsFilter: false,
    oledPresent: Boolean(oledPresent),
    oledScreensaver: true,
    oledTrafficOnly: false,
    oledShowAllowed: false,
    upstream: { ssid: 'MockHomeWiFi', psk: '' },
    links: [],
    targetAlias: uiMeta.defaultTargetAlias || 'target.local',
    policy: {
      generation: 1,
      block: JSON.parse(readFileSync(starterBlockPath, 'utf8')),
      allow: JSON.parse(readFileSync(starterAllowPath, 'utf8')),
    },
    reservations: [
      { ip: '192.168.77.10', mac: 'AA:BB:CC:DD:EE:10', profile: 'target', name: 'Target' },
      { ip: '192.168.77.11', mac: 'AA:BB:CC:DD:EE:11', profile: 'phone', name: 'Android' },
    ],
    connected: [
      { ip: '192.168.77.10', mac: 'AA:BB:CC:DD:EE:10' },
      { ip: '192.168.77.11', mac: 'AA:BB:CC:DD:EE:11' },
    ],
    clientProfiles: {
      target: 'target',
      phone: 'phone',
    },
    sessions: new Map(), // sid -> csrf
  };

  function recomputeState() {
    if (!state.physicalSwitchOn || !state.webInternetOn) {
      state.state = 'OFFLINE_LOCAL';
    } else if (!state.upstream.ssid) {
      state.state = 'OFFLINE_LOCAL';
    } else {
      state.state = 'ONLINE_FILTERED';
    }
  }

  const server = createServer(async (req, res) => {
    const addr = server.address();
    const listenPort = typeof addr === 'object' && addr ? addr.port : port;
    const allowedHosts = new Set([
      `127.0.0.1:${listenPort}`,
      `localhost:${listenPort}`,
      '192.168.77.1',
      '192.168.77.1:80',
      adminHost,
      `${adminHost}:80`,
      'airtrap.local',
      'airtrap.local:80',
      'router.local',
      'router.local:80',
    ]);

    const url = new URL(req.url || '/', `http://127.0.0.1:${listenPort}`);
    const path = url.pathname;
    const hostHdr = String(req.headers.host || '').toLowerCase();
    const originHdr = req.headers.origin ? String(req.headers.origin) : '';
    const profileHdr = String(req.headers['x-mock-profile'] || 'phone');

    // Mock-only hardware simulation control
    if (req.method === 'POST' && path === '/__mock/switch') {
      const body = await readJsonBody(req).catch(() => ({}));
      state.physicalSwitchOn = Boolean(body.on);
      if (!state.physicalSwitchOn) state.webInternetOn = false;
      recomputeState();
      return sendJson(res, 200, { physicalSwitchOn: state.physicalSwitchOn, state: state.state });
    }
    if (req.method === 'POST' && path === '/__mock/connected') {
      const body = await readJsonBody(req).catch(() => ({}));
      if (Array.isArray(body.connected)) state.connected = body.connected;
      return sendJson(res, 200, { connected: state.connected });
    }

    // Captive portal probes
    if (req.method === 'GET' && PROBE_PATHS.has(path)) {
      if (profileHdr === 'target' || state.portalMode === 'off') {
        return sendJson(res, 404, { error: 'Not Found' });
      }
      if (state.portalMode === 'exp-204') {
        res.writeHead(204, { 'Cache-Control': 'no-store' });
        return res.end();
      }
      res.writeHead(302, { Location: 'http://192.168.77.1/', 'Cache-Control': 'no-store' });
      return res.end();
    }

    const hostOk = isAllowedHost(hostHdr, allowedHosts);
    if (!hostOk) {
      if (req.method === 'GET' && profileHdr !== 'target' && state.portalMode === 'auto-popup' && !path.startsWith('/api/')) {
        res.writeHead(302, { Location: 'http://192.168.77.1/', 'Cache-Control': 'no-store' });
        return res.end();
      }
      return sendJson(res, 403, { error: 'Forbidden host' });
    }

    const originOk = !originHdr || (() => {
      if (!originHdr.startsWith('http://')) return false;
      const hostPart = originHdr.slice(7);
      return !/[/?#@]/.test(hostPart) && allowedHosts.has(hostPart.toLowerCase());
    })();

    // Public UI & read endpoints
    if (req.method === 'GET' && (path === '/' || path === '/index.html')) {
      res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8', 'Cache-Control': 'no-store' });
      return res.end(bundledHtml);
    }
    if (req.method === 'GET' && path === '/api/status') {
      return sendJson(res, 200, {
        state: state.state,
        fault: state.fault,
        physicalSwitchOn: state.physicalSwitchOn,
        webInternetOn: state.webInternetOn,
        persistInternet: state.persistInternet,
        requireHwSwitch: state.requireHwSwitch,
        switchConfigurable: state.switchConfigurable,
        switchGpio: state.switchGpio,
        reverseDnsFilter: state.reverseDnsFilter,
        oledPresent: state.oledPresent,
        oledScreensaver: state.oledScreensaver,
        oledTrafficOnly: state.oledTrafficOnly,
        oledShowAllowed: state.oledShowAllowed,
        firewallMode: state.firewallMode,
        portalMode: state.portalMode,
        clients: state.clients,
        maxClients: state.maxClients,
        channel: state.channel,
        drops: state.drops,
        dropReasons: { gateClosed: 0, nonIpv4: 0, inbound: 0, spoofed: 0, privateDst: 0, dotDoq: 0, fragment: 0, blocklist: 0, allowlist: 0, dnsPolicy: 0 },
        freeHeap: 158000,
        minFreeHeap: state.minFreeHeap,
      });
    }
    if (req.method === 'GET' && path === '/api/links') {
      const targetResv = state.reservations.find((r) => r.profile === 'target');
      const liveConn = targetResv
        ? state.connected.find((c) => c.mac.toUpperCase() === targetResv.mac.toUpperCase() && c.ip)
        : null;
      const targetIp = liveConn?.ip || targetResv?.ip || '';
      const links = state.links.map((l) => {
        if (targetIp && /^http:\/\/[^/:?]+/.test(l.url)) {
          return { label: l.label, url: l.url.replace(/^http:\/\/[^/:?]+/, `http://${targetIp}`) };
        }
        return l;
      });
      return sendJson(res, 200, { links });
    }

    if (req.method === 'GET' && path === '/api/auth/session') {
      const cookies = parseCookies(req.headers.cookie);
      const existingCsrf = cookies.sid ? state.sessions.get(cookies.sid) : undefined;
      if (existingCsrf) {
        return sendJson(res, 200, {
          authenticated: true,
          passwordRequired: state.passwordRequired,
          hasPassword: state.hasPassword,
          csrfToken: existingCsrf,
        });
      }
      if (!state.passwordRequired) {
        const sid = randomBytes(16).toString('hex');
        const csrfToken = randomBytes(16).toString('hex');
        state.sessions.set(sid, csrfToken);
        return sendJson(
          res,
          200,
          { authenticated: true, passwordRequired: false, hasPassword: state.hasPassword, csrfToken },
          { 'Set-Cookie': `sid=${sid}; HttpOnly; SameSite=Strict; Path=/` }
        );
      }
      return sendJson(res, 200, {
        authenticated: false,
        passwordRequired: true,
        hasPassword: state.hasPassword,
      });
    }

    // Login (with exponential backoff after 5 consecutive failures)
    if (req.method === 'POST' && path === '/api/auth/login') {
      if (!originOk) return sendJson(res, 403, { error: 'Invalid origin' });
      if (state.passwordRequired && Date.now() < state.loginLockUntil) {
        return sendJson(res, 429, { error: 'Too many failed attempts; wait a moment and retry' });
      }
      const body = await readJsonBody(req).catch(() => null);
      const ok = !state.passwordRequired || (body && safeEq(body.password, currentAdminPassword));
      if (!ok) {
        state.loginFails++;
        if (state.loginFails >= 5) {
          const shift = Math.min(state.loginFails - 5, 5);
          state.loginLockUntil = Date.now() + Math.min(1000 << shift, 30000);
        }
        return sendJson(res, 401, { error: 'Invalid password' });
      }
      state.loginFails = 0;
      state.loginLockUntil = 0;
      const sid = randomBytes(16).toString('hex');
      const csrfToken = randomBytes(16).toString('hex');
      state.sessions.set(sid, csrfToken);
      return sendJson(
        res,
        200,
        { ok: true, passwordRequired: state.passwordRequired, hasPassword: state.hasPassword, csrfToken },
        { 'Set-Cookie': `sid=${sid}; HttpOnly; SameSite=Strict; Path=/` }
      );
    }

    if (!path.startsWith('/api/')) return sendJson(res, 404, { error: 'Not Found' });

    const cookies = parseCookies(req.headers.cookie);
    const expectedCsrf = cookies.sid ? state.sessions.get(cookies.sid) : undefined;
    if (!expectedCsrf) return sendJson(res, 401, { error: 'Unauthorized' });

    // Authenticated GETs
    if (req.method === 'GET' && path === '/api/upstream') {
      return sendJson(res, 200, { ssid: state.upstream.ssid, configured: Boolean(state.upstream.ssid) });
    }
    if (req.method === 'GET' && path === '/api/policy') {
      if (url.searchParams.get('format') === 'bin') {
        const bin = compilePolicy({
          generation: state.policy.generation,
          block: state.policy.block,
          allow: state.policy.allow,
        });
        res.writeHead(200, { 'Content-Type': 'application/octet-stream', 'Cache-Control': 'no-store' });
        return res.end(bin);
      }
      return sendJson(res, 200, { ...state.policy, truncated: false });
    }
    if (req.method === 'GET' && path === '/api/clients') {
      return sendJson(res, 200, {
        clients: state.reservations,
        connected: state.connected,
        targetAlias: state.targetAlias,
      });
    }
    if (req.method === 'GET' && path === '/api/log') {
      const sampleBlocked = (state.policy.block?.domains || []).slice(0, 3).map((d, i) => ({
        t: 10 + i,
        action: 'blocked',
        domain: d,
      }));
      const sampleAllowed = (state.policy.allow?.domains || []).slice(0, 2).map((d, i) => ({
        t: 20 + i,
        action: 'allowed',
        domain: d,
      }));
      const dns = [...sampleBlocked, ...sampleAllowed];
      return sendJson(res, 200, {
        uptimeSec: Math.floor(process.uptime()),
        totalDrops: state.drops,
        dropReasons: { gateClosed: 0, nonIpv4: 0, inbound: 0, spoofed: 0, privateDst: 0, dotDoq: 0, fragment: 0, blocklist: 0, allowlist: 0, dnsPolicy: 0 },
        dnsTotalSeen: dns.length,
        dns,
      });
    }

    // Mutating routes require Origin + CSRF
    if (!originOk) return sendJson(res, 403, { error: 'Invalid origin' });
    if (!safeEq(req.headers['x-csrf-token'], expectedCsrf)) {
      return sendJson(res, 403, { error: 'Invalid CSRF token' });
    }

    // Binary policy upload matches real browser UI wire format (application/octet-stream)
    const contentType = String(req.headers['content-type'] || '').toLowerCase();
    if (req.method === 'PUT' && path === '/api/policy' && contentType.includes('application/octet-stream')) {
      try {
        const raw = await readRawBody(req, policySlotSize);
        const decoded = decodePolicyBinaryV2(raw, { magic: policyMagic });
        const nextGen = decoded.generation || (state.policy.generation + 1);
        state.policy = {
          generation: nextGen,
          block: decoded.block,
          allow: decoded.allow,
        };
        return sendJson(res, 200, { ok: true, generation: nextGen });
      } catch (err) {
        return sendJson(res, 400, { error: err.message });
      }
    }

    const body = await readJsonBody(req).catch(() => null);
    if (body === null) return sendJson(res, 400, { error: 'Invalid JSON' });

    if (req.method === 'POST' && path === '/api/auth/logout') {
      state.sessions.delete(cookies.sid);
      return sendJson(res, 200, { ok: true }, { 'Set-Cookie': 'sid=; Max-Age=0; Path=/' });
    }
    if (req.method === 'POST' && path === '/api/auth/password') {
      if (typeof body.requirePassword === 'boolean') {
        if (body.requirePassword && !state.hasPassword) {
          return sendJson(res, 400, { error: 'Set an admin password first before enabling password protection' });
        }
        state.passwordRequired = body.requirePassword;
        return sendJson(res, 200, { ok: true, passwordRequired: state.passwordRequired });
      }
      if (typeof body.currentPassword !== 'string' || typeof body.newPassword !== 'string') {
        return sendJson(res, 400, { error: 'Missing password fields' });
      }
      if (body.newPassword.length < 4 || body.newPassword.length > 64) {
        return sendJson(res, 400, { error: 'New password must be 4-64 characters' });
      }
      if (state.hasPassword && !safeEq(body.currentPassword, currentAdminPassword)) {
        return sendJson(res, 401, { error: 'Current password is incorrect' });
      }
      currentAdminPassword = body.newPassword;
      state.hasPassword = true;
      for (const sid of [...state.sessions.keys()]) {
        if (sid !== cookies.sid) state.sessions.delete(sid);
      }
      return sendJson(res, 200, { ok: true, hasPassword: true });
    }
    if (req.method === 'POST' && path === '/api/internet') {
      const enabled = Boolean(body.enabled);
      if (enabled && state.requireHwSwitch && !state.physicalSwitchOn) {
        return sendJson(res, 409, { error: 'Physical switch is OFF' });
      }
      state.webInternetOn = enabled;
      if (enabled && !state.requireHwSwitch) state.physicalSwitchOn = true;
      recomputeState();
      return sendJson(res, 200, { state: state.state, webInternetOn: state.webInternetOn });
    }
    if (req.method === 'POST' && path === '/api/options') {
      if (Object.hasOwn(body, 'switchGpio')) {
        if (!state.switchConfigurable) {
          return sendJson(res, 400, { error: 'Button GPIO is fixed on this board' });
        }
        const pin = body.switchGpio;
        if (!Number.isInteger(pin) || pin < 0 || pin > 48 || pin === 18 || pin === 19) {
          return sendJson(res, 400, { error: 'Invalid or reserved GPIO pin' });
        }
        if (pin !== state.switchGpio) {
          state.switchGpio = pin;
          state.physicalSwitchOn = false;
          state.webInternetOn = false;
          recomputeState();
        }
      }
      if (typeof body.persistInternet === 'boolean') state.persistInternet = body.persistInternet;
      if (typeof body.requireHwSwitch === 'boolean') state.requireHwSwitch = body.requireHwSwitch;
      if (typeof body.reverseDnsFilter === 'boolean') state.reverseDnsFilter = body.reverseDnsFilter;
      if (typeof body.oledScreensaver === 'boolean') state.oledScreensaver = body.oledScreensaver;
      if (typeof body.oledTrafficOnly === 'boolean') state.oledTrafficOnly = body.oledTrafficOnly;
      if (typeof body.oledShowAllowed === 'boolean') state.oledShowAllowed = body.oledShowAllowed;
      return sendJson(res, 200, {
        ok: true,
        persistInternet: state.persistInternet,
        requireHwSwitch: state.requireHwSwitch,
        switchConfigurable: state.switchConfigurable,
        switchGpio: state.switchGpio,
        reverseDnsFilter: state.reverseDnsFilter,
        oledPresent: state.oledPresent,
        oledScreensaver: state.oledScreensaver,
        oledTrafficOnly: state.oledTrafficOnly,
        oledShowAllowed: state.oledShowAllowed,
        state: state.state,
        webInternetOn: state.webInternetOn,
      });
    }
    if (req.method === 'POST' && path === '/api/mode') {
      if (body.mode !== 'blocklist' && body.mode !== 'allowlist') {
        return sendJson(res, 400, { error: 'Invalid mode' });
      }
      state.firewallMode = body.mode;
      return sendJson(res, 200, { firewallMode: state.firewallMode });
    }
    if (req.method === 'POST' && path === '/api/portal') {
      if (!['off', 'auto-popup', 'exp-204'].includes(body.mode)) {
        return sendJson(res, 400, { error: 'Invalid portal mode' });
      }
      state.portalMode = body.mode;
      return sendJson(res, 200, { portalMode: state.portalMode });
    }
    if (req.method === 'PUT' && path === '/api/upstream') {
      if (typeof body.ssid !== 'string' || body.ssid.length > 32) {
        return sendJson(res, 400, { error: 'Invalid SSID' });
      }
      state.upstream.ssid = body.ssid;
      if (body.clearPsk === true) {
        state.upstream.psk = '';
      } else if (typeof body.psk === 'string' && body.psk.length > 0) {
        if (body.psk.length < 8 || body.psk.length > 63) {
          return sendJson(res, 400, { error: 'PSK must be 8..63 chars' });
        }
        state.upstream.psk = body.psk;
      }
      recomputeState();
      return sendJson(res, 200, { ok: true });
    }
    if (req.method === 'POST' && path === '/api/upstream/scan') {
      return sendJson(res, 200, {
        networks: [
          { ssid: 'MockHomeWiFi', channel: 6, rssi: -52 },
          { ssid: 'GuestNet', channel: 11, rssi: -71 },
        ],
      });
    }
    if (req.method === 'PUT' && path === '/api/links') {
      if (!Array.isArray(body.links) || body.links.length > 16) {
        return sendJson(res, 400, { error: 'Invalid links list' });
      }
      for (const l of body.links) {
        if (!l || typeof l.label !== 'string' || !l.label || !/^https?:\/\/\S+$/.test(l.url || '')) {
          return sendJson(res, 400, { error: 'Unsafe or invalid link entry' });
        }
      }
      state.links = body.links;
      return sendJson(res, 200, { links: state.links });
    }
    if (req.method === 'POST' && path === '/api/log/clear') {
      state.drops = 0;
      return sendJson(res, 200, { ok: true });
    }
    if (req.method === 'POST' && path === '/api/links/probe') {
      const results = state.links.map((l) => {
        try {
          const u = new URL(l.url);
          const port = Number(u.port || (u.protocol === 'https:' ? 443 : 80));
          return { label: l.label, host: u.hostname, port, open: port === 10101 || port === 8084, latencyMs: 6 };
        } catch {
          return null;
        }
      }).filter(Boolean);
      return sendJson(res, 200, { results });
    }
    if (req.method === 'PUT' && path === '/api/clients') {
      if (!Array.isArray(body.clients) || body.clients.length > 8) {
        return sendJson(res, 400, { error: 'Invalid clients list' });
      }
      state.reservations = body.clients;
      if (typeof body.targetAlias === 'string') {
        state.targetAlias = body.targetAlias;
      }
      return sendJson(res, 200, { ok: true });
    }
    if (req.method === 'PUT' && path === '/api/policy') {
      try {
        const nextGen = state.policy.generation + 1;
        compilePolicy({ generation: nextGen, block: body.block, allow: body.allow });
        state.policy = { generation: nextGen, block: body.block, allow: body.allow };
        return sendJson(res, 200, { ok: true, generation: nextGen });
      } catch (err) {
        return sendJson(res, 400, { error: err.message });
      }
    }

    return sendJson(res, 404, { error: 'Not Found' });
  });

  return { server, state };
}

if (import.meta.url === `file://${process.argv[1]}`) {
  const { server } = createMockRouter();
  const port = Number(process.env.MOCK_PORT || 8088);
  server.listen(port, '127.0.0.1', () => {
    console.log(`[mock-router] Listening on http://127.0.0.1:${port} (admin password: ${process.env.MOCK_ADMIN_PASSWORD || 'admin1234'})`);
  });
}
