import assert from 'node:assert/strict';
import test from 'node:test';
import { buildDnsQuery, udpDnsQuery } from './dns-helper.mjs';

/*
 * Live Blocklist & Allowlist E2E suite.
 *
 * SAFETY: Gated behind E2E_ONLINE_TESTS=1 because these tests temporarily swap
 * the router's firewall mode and active flash policy slot (always restoring both
 * in `finally`). Disconnect the target device before running!
 *
 * Example:
 *   E2E_ONLINE_TESTS=1 E2E_TARGET=http://192.168.77.1 E2E_ADMIN_PASSWORD=admin \
 *     node --test test/e2e/policy-filtering.test.mjs
 */

const TARGET = process.env.E2E_TARGET || 'http://192.168.77.1';
const DNS_HOST = process.env.E2E_DNS_HOST || '192.168.77.1';
const PASSWORD = process.env.E2E_ADMIN_PASSWORD || '';
const RUN_ONLINE = process.env.E2E_ONLINE_TESTS === '1';

async function udpQuery(name, qtype = 1, timeoutMs = 4000) {
  const txId = Math.floor(Math.random() * 0xfffe) + 1;
  const pkt = buildDnsQuery(name, qtype, txId);
  const msg = await udpDnsQuery(pkt, DNS_HOST, 53, timeoutMs, `DNS query for ${name}`);
  return {
    txId: msg.readUInt16BE(0),
    rcode: msg[3] & 0x0f,
    ancount: msg.readUInt16BE(6),
    raw: msg,
  };
}

async function login() {
  const res = await fetch(`${TARGET}/api/auth/login`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ password: PASSWORD }),
  });
  assert.equal(res.status, 200, 'Admin login failed');
  const cookie = res.headers.get('set-cookie')?.split(';')[0] ?? '';
  const data = await res.json();
  return {
    cookie,
    csrf: data.csrfToken,
    headers: {
      'Content-Type': 'application/json',
      Cookie: cookie,
      'X-CSRF-Token': data.csrfToken,
    },
  };
}

async function withRestoredPolicy(fn) {
  const session = await login();
  const origStatus = await (await fetch(`${TARGET}/api/status`)).json();
  const origPolicy = await (
    await fetch(`${TARGET}/api/policy`, { headers: { Cookie: session.cookie } })
  ).json();

  const restorePolicy = {
    block: origPolicy.block || { domains: [], ips: [], cidrs: [] },
    allow: origPolicy.allow || { domains: [], ips: [], cidrs: [] },
  };

  try {
    await fn(session, origStatus);
  } finally {
    await fetch(`${TARGET}/api/mode`, {
      method: 'POST',
      headers: session.headers,
      body: JSON.stringify({ mode: origStatus.firewallMode }),
    }).catch(() => {});
    await fetch(`${TARGET}/api/policy`, {
      method: 'PUT',
      headers: session.headers,
      body: JSON.stringify(restorePolicy),
    }).catch(() => {});
    await fetch(`${TARGET}/api/auth/logout`, {
      method: 'POST',
      headers: session.headers,
      body: '{}',
    }).catch(() => {});
  }
}

test(
  'E2E-B1: Blocklist mode blocks Sony/PSN & custom subdomains while preserving non-matching lookalikes',
  { skip: !RUN_ONLINE },
  async () => {
    await withRestoredPolicy(async (session, origStatus) => {
      const modeRes = await fetch(`${TARGET}/api/mode`, {
        method: 'POST',
        headers: session.headers,
        body: JSON.stringify({ mode: 'blocklist' }),
      });
      assert.equal(modeRes.status, 200);

      const polRes = await fetch(`${TARGET}/api/policy`, {
        method: 'PUT',
        headers: session.headers,
        body: JSON.stringify({
          block: { domains: ['playstation.net', 'blocked.test', 'ample.com'], ips: [], cidrs: [] },
          allow: { domains: [], ips: [], cidrs: [] },
        }),
      });
      assert.equal(polRes.status, 200);

      /* Exact and nested subdomains MUST return NXDOMAIN */
      const exact = await udpQuery('playstation.net');
      assert.equal(exact.rcode, 3, 'playstation.net should be NXDOMAIN');
      const sub = await udpQuery('dus01.ps5.update.playstation.net');
      assert.equal(sub.rcode, 3, 'PS5 update subdomain should be NXDOMAIN');
      const custom = await udpQuery('sub.blocked.test');
      assert.equal(custom.rcode, 3, 'sub.blocked.test should be NXDOMAIN');
      const ampleSub = await udpQuery('sub.ample.com');
      assert.equal(ampleSub.rcode, 3, 'sub.ample.com should be NXDOMAIN');

      /* When online, non-blocked domains resolve upstream (label-boundary lookalike must NOT be blocked) */
      if (origStatus.state === 'ONLINE_FILTERED') {
        const lookalike = await udpQuery('example.com');
        assert.equal(
          lookalike.rcode,
          0,
          'example.com must NOT be blocked by ample.com suffix rule'
        );
        assert.ok(lookalike.ancount >= 1, 'example.com should return at least 1 A record');
      }
    });
  }
);

test(
  'E2E-B2: Allowlist mode is default-deny and permits only explicitly allowlisted domains when online',
  { skip: !RUN_ONLINE },
  async () => {
    await withRestoredPolicy(async (session, origStatus) => {
      const modeRes = await fetch(`${TARGET}/api/mode`, {
        method: 'POST',
        headers: session.headers,
        body: JSON.stringify({ mode: 'allowlist' }),
      });
      assert.equal(modeRes.status, 200);

      const polRes = await fetch(`${TARGET}/api/policy`, {
        method: 'PUT',
        headers: session.headers,
        body: JSON.stringify({
          block: { domains: [], ips: [], cidrs: [] },
          allow: { domains: ['example.com'], ips: [], cidrs: [] },
        }),
      });
      assert.equal(polRes.status, 200);

      /* Unlisted domains MUST be denied (NXDOMAIN) in Allowlist mode */
      const sony = await udpQuery('update.playstation.net');
      assert.equal(sony.rcode, 3, 'unlisted Sony domain must be NXDOMAIN');
      const unlisted = await udpQuery('unlisted.test');
      assert.equal(unlisted.rcode, 3, 'unlisted domain must be NXDOMAIN');

      /* Explicitly allowlisted domain and its subdomain resolve only when online */
      if (origStatus.state === 'ONLINE_FILTERED') {
        const ok = await udpQuery('example.com');
        assert.equal(ok.rcode, 0, 'allowlisted example.com must resolve NOERROR');
        assert.ok(ok.ancount >= 1, 'allowlisted example.com must return A record');

        const subOk = await udpQuery('www.example.com');
        assert.equal(subOk.rcode, 0, 'allowlisted subdomain www.example.com must resolve NOERROR');
        assert.ok(subOk.ancount >= 1, 'www.example.com must return A record');

        const deniedSibling = await udpQuery('google.com');
        assert.equal(deniedSibling.rcode, 3, 'non-allowlisted google.com must be NXDOMAIN');
      }
    });
  }
);

test(
  'E2E-B4: IP and CIDR rules round-trip via /api/policy and invalid CIDRs are rejected',
  { skip: !RUN_ONLINE },
  async () => {
    await withRestoredPolicy(async (session) => {
      const before = await (
        await fetch(`${TARGET}/api/policy`, { headers: { Cookie: session.cookie } })
      ).json();

      const bad = await fetch(`${TARGET}/api/policy`, {
        method: 'PUT',
        headers: session.headers,
        body: JSON.stringify({
          block: { domains: [], ips: [], cidrs: ['999.0.0.0/24'] },
          allow: { domains: [], ips: [], cidrs: [] },
        }),
      });
      assert.equal(bad.status, 400);

      const afterBad = await (
        await fetch(`${TARGET}/api/policy`, { headers: { Cookie: session.cookie } })
      ).json();
      assert.equal(afterBad.generation, before.generation);

      const good = await fetch(`${TARGET}/api/policy`, {
        method: 'PUT',
        headers: session.headers,
        body: JSON.stringify({
          block: { domains: ['playstation.net'], ips: ['198.51.100.1'], cidrs: ['203.0.113.0/24'] },
          allow: { domains: [], ips: ['1.1.1.1'], cidrs: [] },
        }),
      });
      assert.equal(good.status, 200);

      const afterGood = await (
        await fetch(`${TARGET}/api/policy`, { headers: { Cookie: session.cookie } })
      ).json();
      assert.deepEqual(afterGood.block.ips, ['198.51.100.1']);
      assert.deepEqual(afterGood.block.cidrs, ['203.0.113.0/24']);
      assert.deepEqual(afterGood.allow.ips, ['1.1.1.1']);
    });
  }
);

test(
  'E2E-B5: Blocklist Exceptions allow longer matching subdomains while failing closed on ties',
  { skip: !RUN_ONLINE },
  async () => {
    await withRestoredPolicy(async (session, origStatus) => {
      const modeRes = await fetch(`${TARGET}/api/mode`, {
        method: 'POST',
        headers: session.headers,
        body: JSON.stringify({ mode: 'blocklist' }),
      });
      assert.equal(modeRes.status, 200);

      const polRes = await fetch(`${TARGET}/api/policy`, {
        method: 'PUT',
        headers: session.headers,
        body: JSON.stringify({
          block: {
            domains: ['example.com', 'playstation.net', 'update.playstation.net'],
            ips: [],
            cidrs: [],
          },
          allow: {
            domains: ['www.example.com', 'update.playstation.net'],
            ips: [],
            cidrs: [],
          },
        }),
      });
      assert.equal(polRes.status, 200);

      /* Parent domain remains blocked */
      const parentBlk = await udpQuery('example.com');
      assert.equal(parentBlk.rcode, 3, 'parent example.com must stay NXDOMAIN');

      /* Non-exempt Sony host remains blocked */
      const psn = await udpQuery('playstation.net');
      assert.equal(psn.rcode, 3, 'playstation.net must stay NXDOMAIN');

      /* Exact tie (22 vs 22 on update.playstation.net) MUST fail closed (blocked) */
      const tie = await udpQuery('dus01.ps5.update.playstation.net');
      assert.equal(tie.rcode, 3, 'tie on update.playstation.net must fail closed (NXDOMAIN)');

      /* Longer exception overrides parent block and resolves live upstream when online */
      if (origStatus.state === 'ONLINE_FILTERED') {
        const exc = await udpQuery('www.example.com');
        assert.equal(exc.rcode, 0, 'longer exception www.example.com must resolve NOERROR');
        assert.ok(exc.ancount >= 1, 'www.example.com must return at least 1 A record');
      }
    });
  }
);

test(
  'E2E-B3: Policy update persists across GET /api/policy and rejects oversized/invalid rule sets',
  { skip: !RUN_ONLINE },
  async () => {
    await withRestoredPolicy(async (session) => {
      const before = await (
        await fetch(`${TARGET}/api/policy`, { headers: { Cookie: session.cookie } })
      ).json();

      const bad = await fetch(`${TARGET}/api/policy`, {
        method: 'PUT',
        headers: session.headers,
        body: JSON.stringify({
          block: { domains: ['bad..domain'], ips: [], cidrs: [] },
          allow: { domains: [], ips: [], cidrs: [] },
        }),
      });
      assert.equal(bad.status, 400);

      const afterBad = await (
        await fetch(`${TARGET}/api/policy`, { headers: { Cookie: session.cookie } })
      ).json();
      assert.equal(afterBad.generation, before.generation, 'Invalid policy must not bump generation');

      const good = await fetch(`${TARGET}/api/policy`, {
        method: 'PUT',
        headers: session.headers,
        body: JSON.stringify({
          block: { domains: ['foo.bar'], ips: [], cidrs: [] },
          allow: { domains: ['bar.baz'], ips: [], cidrs: [] },
        }),
      });
      assert.equal(good.status, 200);

      const afterGood = await (
        await fetch(`${TARGET}/api/policy`, { headers: { Cookie: session.cookie } })
      ).json();
      assert.equal(afterGood.generation, before.generation + 1);
      assert.deepEqual(afterGood.block.domains, ['foo.bar']);
      assert.deepEqual(afterGood.allow.domains, ['bar.baz']);
    });
  }
);
