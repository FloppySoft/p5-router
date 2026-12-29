import assert from 'node:assert/strict';
import test from 'node:test';
import { createMockRouter } from '../../../scripts/mock-router.mjs';

async function withMock(opts, fn) {
  const { server } = createMockRouter({ port: 0, adminPassword: 'pw', ...opts });
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
  const { port } = server.address();
  const base = `http://127.0.0.1:${port}`;
  try {
    const loginRes = await fetch(`${base}/api/auth/login`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ password: 'pw' }),
    });
    assert.equal(loginRes.status, 200);
    const cookie = loginRes.headers.get('set-cookie').split(';')[0];
    const { csrfToken } = await loginRes.json();
    const authHeaders = {
      'Content-Type': 'application/json',
      Cookie: cookie,
      'X-CSRF-Token': csrfToken,
    };
    await fn(base, authHeaders);
  } finally {
    await new Promise((resolve) => server.close(resolve));
  }
}

test('MO-01: default mock keeps switch GPIO fixed and reports OLED present', async () => {
  await withMock({}, async (base, authHeaders) => {
    const status = await (await fetch(`${base}/api/status`)).json();
    assert.equal(status.switchConfigurable, false);
    assert.equal(status.switchGpio, 9);
    assert.equal(status.oledPresent, true);

    const res = await fetch(`${base}/api/options`, {
      method: 'POST',
      headers: authHeaders,
      body: JSON.stringify({ switchGpio: 4 }),
    });
    assert.equal(res.status, 400);
  });
});

test('MO-02: configurable headless mock validates switchGpio and fails closed on pin change', async () => {
  await withMock({ switchConfigurable: true, oledPresent: false, switchGpio: 9 }, async (base, authHeaders) => {
    const init = await (await fetch(`${base}/api/status`)).json();
    assert.equal(init.switchConfigurable, true);
    assert.equal(init.switchGpio, 9);
    assert.equal(init.oledPresent, false);

    // Enable physical switch and internet gate
    assert.equal(
      (await fetch(`${base}/__mock/switch`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ on: true }),
      })).status,
      200
    );
    const onRes = await (await fetch(`${base}/api/internet`, {
      method: 'POST',
      headers: authHeaders,
      body: JSON.stringify({ enabled: true }),
    })).json();
    assert.equal(onRes.state, 'ONLINE_FILTERED');

    // Reject reserved/invalid pins without dropping internet or changing pin
    for (const badPin of [-1, 18, 19, 49, 4.5, '4']) {
      const badRes = await fetch(`${base}/api/options`, {
        method: 'POST',
        headers: authHeaders,
        body: JSON.stringify({ switchGpio: badPin }),
      });
      assert.equal(badRes.status, 400, `expected 400 for switchGpio=${JSON.stringify(badPin)}`);
    }
    const stillOn = await (await fetch(`${base}/api/status`)).json();
    assert.equal(stillOn.switchGpio, 9);
    assert.equal(stillOn.state, 'ONLINE_FILTERED');

    // Changing to a valid different pin updates GPIO and fails closed
    const okRes = await fetch(`${base}/api/options`, {
      method: 'POST',
      headers: authHeaders,
      body: JSON.stringify({ switchGpio: 4 }),
    });
    assert.equal(okRes.status, 200);
    const body = await okRes.json();
    assert.equal(body.switchGpio, 4);
    assert.equal(body.webInternetOn, false);
    assert.equal(body.state, 'OFFLINE_LOCAL');
    assert.equal(body.oledPresent, false);

    const after = await (await fetch(`${base}/api/status`)).json();
    assert.equal(after.physicalSwitchOn, false);
    assert.equal(after.webInternetOn, false);
    assert.equal(after.state, 'OFFLINE_LOCAL');
    assert.equal(after.switchGpio, 4);
  });
});

test('MO-03: mock binary policy upload rejects payloads larger than active policySlotSize', async () => {
  await withMock({}, async (base, authHeaders) => {
    const oversized = Buffer.alloc(65537, 0);
    // Use current profile's policySlotSize + 1 so this test works on both 64 KiB and 512 KiB profiles
    const html = await (await fetch(`${base}/`)).text();
    const m = html.match(/0 B \/ (\d+)K/);
    assert.ok(m, 'expected policy slot label in HTML');
    const slotBytes = Number(m[1]) * 1024;
    const body = slotBytes === 65536 ? oversized : Buffer.alloc(slotBytes + 1, 0);

    const res = await fetch(`${base}/api/policy`, {
      method: 'PUT',
      headers: {
        ...authHeaders,
        'Content-Type': 'application/octet-stream',
      },
      body,
    });
    assert.equal(res.status, 400);
  });
});
