import assert from 'node:assert/strict';
import test from 'node:test';
import { loadProfileMeta } from '../../scripts/ui-profile-helper.mjs';

const TARGET = process.env.E2E_TARGET || 'http://192.168.77.1';
const PASSWORD = process.env.E2E_ADMIN_PASSWORD || '';
const IS_MOCK = process.env.E2E_MOCK === '1';
const { uiMeta } = loadProfileMeta(process.cwd());

async function login() {
  const res = await fetch(`${TARGET}/api/auth/login`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ password: PASSWORD }),
  });
  const cookie = res.headers.get('set-cookie')?.split(';')[0] ?? '';
  const data = await res.json();
  return { cookie, csrf: data.csrfToken };
}

test('E2E-P1: link-portal UI is served unauthenticated', async () => {
  const res = await fetch(`${TARGET}/`);
  assert.equal(res.status, 200);
  const ct = res.headers.get('content-type') || '';
  assert.match(ct, /text\/html/);
  const html = await res.text();
  const title = uiMeta.title || 'airtrap router';
  const slotKb = Math.round(Number(uiMeta.policySlotSize || 524288) / 1024);
  assert.ok(html.includes(`<title>${title}</title>`), `expected <title>${title}</title>`);
  assert.ok(html.includes(`0 B / ${slotKb}K`), `expected policy slot label 0 B / ${slotKb}K`);
});

test('E2E-P2: captive-portal probe isolation (phone vs target)', { skip: !IS_MOCK }, async () => {
  const { cookie, csrf } = await login();
  const headers = { 'Content-Type': 'application/json', Cookie: cookie, 'X-CSRF-Token': csrf };

  await fetch(`${TARGET}/api/portal`, { method: 'POST', headers, body: JSON.stringify({ mode: 'auto-popup' }) });

  const phone302 = await fetch(`${TARGET}/generate_204`, {
    redirect: 'manual',
    headers: { 'X-Mock-Profile': 'phone' },
  });
  assert.equal(phone302.status, 302);
  assert.equal(phone302.headers.get('location'), 'http://192.168.77.1/');

  const targetProbe = await fetch(`${TARGET}/generate_204`, {
    redirect: 'manual',
    headers: { 'X-Mock-Profile': 'target' },
  });
  assert.equal(targetProbe.status, 404);

  await fetch(`${TARGET}/api/portal`, { method: 'POST', headers, body: JSON.stringify({ mode: 'exp-204' }) });
  const phone204 = await fetch(`${TARGET}/generate_204`, {
    redirect: 'manual',
    headers: { 'X-Mock-Profile': 'phone' },
  });
  assert.equal(phone204.status, 204);

  const targetStill404 = await fetch(`${TARGET}/generate_204`, {
    redirect: 'manual',
    headers: { 'X-Mock-Profile': 'target' },
  });
  assert.equal(targetStill404.status, 404);
});

test('E2E-P3: links CRUD rejects unsafe schemes and persists valid URLs', async () => {
  const { cookie, csrf } = await login();
  const headers = { 'Content-Type': 'application/json', Cookie: cookie, 'X-CSRF-Token': csrf };

  const bad = await fetch(`${TARGET}/api/links`, {
    method: 'PUT',
    headers,
    body: JSON.stringify({ links: [{ label: 'Bad', url: 'javascript:alert(1)' }] }),
  });
  assert.equal(bad.status, 400);

  const good = await fetch(`${TARGET}/api/links`, {
    method: 'PUT',
    headers,
    body: JSON.stringify({ links: [{ label: 'Test Payload', url: 'http://192.168.77.10:8080/test' }] }),
  });
  assert.equal(good.status, 200);

  const pub = await (await fetch(`${TARGET}/api/links`)).json();
  assert.equal(pub.links[0].label, 'Test Payload');
});

test('E2E-P4: invalid policy update is rejected without incrementing generation', async () => {
  const { cookie, csrf } = await login();
  const headers = { 'Content-Type': 'application/json', Cookie: cookie, 'X-CSRF-Token': csrf };

  const before = await (await fetch(`${TARGET}/api/policy`, { headers: { Cookie: cookie } })).json();
  const bad = await fetch(`${TARGET}/api/policy`, {
    method: 'PUT',
    headers,
    body: JSON.stringify({ block: { domains: ['sony.com'], cidrs: ['999.0.0.0/24'] }, allow: {} }),
  });
  assert.equal(bad.status, 400);

  const after = await (await fetch(`${TARGET}/api/policy`, { headers: { Cookie: cookie } })).json();
  assert.equal(after.generation, before.generation);
});

test('E2E-P5: upstream GET never leaks stored password', async () => {
  const { cookie } = await login();
  const up = await (await fetch(`${TARGET}/api/upstream`, { headers: { Cookie: cookie } })).json();
  assert.equal('psk' in up, false);
  assert.equal('password' in up, false);
});

test('E2E-P6: GET /api/links dynamically follows pinned target MAC IP', { skip: !IS_MOCK }, async () => {
  const { cookie, csrf } = await login();
  const headers = { 'Content-Type': 'application/json', Cookie: cookie, 'X-CSRF-Token': csrf };

  const pinRes = await fetch(`${TARGET}/api/clients`, {
    method: 'PUT',
    headers,
    body: JSON.stringify({
      clients: [{ ip: '192.168.77.10', mac: 'AA:BB:CC:DD:EE:10', profile: 'target', name: 'Target' }],
    }),
  });
  assert.equal(pinRes.status, 200);

  const linksRes = await fetch(`${TARGET}/api/links`, {
    method: 'PUT',
    headers,
    body: JSON.stringify({ links: [{ label: 'ShadowMount+', url: 'http://192.168.77.10:10101/lib' }] }),
  });
  assert.equal(linksRes.status, 200);

  const connRes = await fetch(`${TARGET}/__mock/connected`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ connected: [{ ip: '192.168.77.42', mac: 'AA:BB:CC:DD:EE:10' }] }),
  });
  assert.equal(connRes.status, 200);

  const pub = await (await fetch(`${TARGET}/api/links`)).json();
  assert.equal(pub.links[0].label, 'ShadowMount+');
  assert.equal(pub.links[0].url, 'http://192.168.77.42:10101/lib');
});
