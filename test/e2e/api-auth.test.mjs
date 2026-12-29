import assert from 'node:assert/strict';
import test from 'node:test';

const TARGET = process.env.E2E_TARGET || 'http://192.168.77.1';
const PASSWORD = process.env.E2E_ADMIN_PASSWORD || '';
const IS_MOCK = process.env.E2E_MOCK === '1';

async function login() {
  const res = await fetch(`${TARGET}/api/auth/login`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ password: PASSWORD }),
  });
  assert.equal(res.status, 200);
  const cookie = res.headers.get('set-cookie')?.split(';')[0] ?? '';
  const data = await res.json();
  assert.ok(data.csrfToken);
  return { cookie, csrf: data.csrfToken };
}

test('E2E-A1: unauthenticated admin endpoints return 401', async () => {
  for (const [method, path] of [
    ['GET', '/api/policy'],
    ['GET', '/api/upstream'],
    ['POST', '/api/internet'],
  ]) {
    const res = await fetch(`${TARGET}${path}`, { method });
    assert.equal(res.status, 401, `${method} ${path} should be 401`);
  }
});

test('E2E-A2: wrong password is 401 and foreign Origin is 403', async () => {
  const badPw = await fetch(`${TARGET}/api/auth/login`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ password: 'definitely-wrong-password' }),
  });
  assert.equal(badPw.status, 401);

  const badOrigin = await fetch(`${TARGET}/api/auth/login`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', Origin: 'http://evil.example' },
    body: JSON.stringify({ password: PASSWORD }),
  });
  assert.equal(badOrigin.status, 403);
});

test('E2E-A3: CSRF token enforced on mutating admin endpoints', async () => {
  const { cookie } = await login();

  const missing = await fetch(`${TARGET}/api/mode`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', Cookie: cookie },
    body: JSON.stringify({ mode: 'allowlist' }),
  });
  assert.equal(missing.status, 403);

  const wrong = await fetch(`${TARGET}/api/mode`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json', Cookie: cookie, 'X-CSRF-Token': 'wrong' },
    body: JSON.stringify({ mode: 'allowlist' }),
  });
  assert.equal(wrong.status, 403);
});

test('E2E-A4: physical switch overrides web internet ON (mock simulation)', { skip: !IS_MOCK }, async () => {
  const { cookie, csrf } = await login();
  const headers = { 'Content-Type': 'application/json', Cookie: cookie, 'X-CSRF-Token': csrf };

  await fetch(`${TARGET}/__mock/switch`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ on: false }),
  });

  const denied = await fetch(`${TARGET}/api/internet`, {
    method: 'POST',
    headers,
    body: JSON.stringify({ enabled: true }),
  });
  assert.equal(denied.status, 409);

  await fetch(`${TARGET}/__mock/switch`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ on: true }),
  });

  const enabled = await fetch(`${TARGET}/api/internet`, {
    method: 'POST',
    headers,
    body: JSON.stringify({ enabled: true }),
  });
  assert.equal(enabled.status, 200);
  assert.equal((await enabled.json()).state, 'ONLINE_FILTERED');

  await fetch(`${TARGET}/__mock/switch`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ on: false }),
  });

  const st = await (await fetch(`${TARGET}/api/status`)).json();
  assert.equal(st.state, 'OFFLINE_LOCAL');
  assert.equal(st.webInternetOn, false);
});

test('E2E-A5: hybrid mode toggle and logout invalidation', async () => {
  const { cookie, csrf } = await login();
  const headers = { 'Content-Type': 'application/json', Cookie: cookie, 'X-CSRF-Token': csrf };

  const sw = await fetch(`${TARGET}/api/mode`, {
    method: 'POST',
    headers,
    body: JSON.stringify({ mode: 'allowlist' }),
  });
  assert.equal(sw.status, 200);
  assert.equal((await (await fetch(`${TARGET}/api/status`)).json()).firewallMode, 'allowlist');

  await fetch(`${TARGET}/api/mode`, {
    method: 'POST',
    headers,
    body: JSON.stringify({ mode: 'blocklist' }),
  });

  const lo = await fetch(`${TARGET}/api/auth/logout`, { method: 'POST', headers, body: '{}' });
  assert.equal(lo.status, 200);

  const afterLogout = await fetch(`${TARGET}/api/policy`, { headers: { Cookie: cookie } });
  assert.equal(afterLogout.status, 401);
});

test('E2E-A6: password change verifies current password and invalidates other sessions', { skip: !IS_MOCK }, async () => {
  const s1 = await login();
  const s2 = await login();
  const h1 = { 'Content-Type': 'application/json', Cookie: s1.cookie, 'X-CSRF-Token': s1.csrf };

  const badCur = await fetch(`${TARGET}/api/auth/password`, {
    method: 'POST',
    headers: h1,
    body: JSON.stringify({ currentPassword: 'wrong', newPassword: 'newpassword1' }),
  });
  assert.equal(badCur.status, 401);

  const tooShort = await fetch(`${TARGET}/api/auth/password`, {
    method: 'POST',
    headers: h1,
    body: JSON.stringify({ currentPassword: PASSWORD, newPassword: 'ab' }),
  });
  assert.equal(tooShort.status, 400);

  const changed = await fetch(`${TARGET}/api/auth/password`, {
    method: 'POST',
    headers: h1,
    body: JSON.stringify({ currentPassword: PASSWORD, newPassword: 'newpassword1' }),
  });
  assert.equal(changed.status, 200);

  /* Other session invalidated */
  const s2Check = await fetch(`${TARGET}/api/policy`, { headers: { Cookie: s2.cookie } });
  assert.equal(s2Check.status, 401);

  /* Old password rejected, new password accepted */
  const oldLogin = await fetch(`${TARGET}/api/auth/login`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ password: PASSWORD }),
  });
  assert.equal(oldLogin.status, 401);

  const newLogin = await fetch(`${TARGET}/api/auth/login`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ password: 'newpassword1' }),
  });
  assert.equal(newLogin.status, 200);

  /* Restore original mock password */
  const restore = await fetch(`${TARGET}/api/auth/password`, {
    method: 'POST',
    headers: h1,
    body: JSON.stringify({ currentPassword: 'newpassword1', newPassword: PASSWORD }),
  });
  assert.equal(restore.status, 200);
});
