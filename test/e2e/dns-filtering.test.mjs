import assert from 'node:assert/strict';
import net from 'node:net';
import test from 'node:test';
import { buildDnsQuery, udpDnsQuery } from './dns-helper.mjs';

const DNS_HOST = process.env.E2E_DNS_HOST || '192.168.77.1';
const RUN_LIVE = process.env.E2E_LIVE === '1';

function udpQuery(pkt, host = DNS_HOST, port = 53, timeoutMs = 2500) {
  return udpDnsQuery(pkt, host, port, timeoutMs, 'DNS UDP');
}

function tcpQuery(pkt, host = DNS_HOST, port = 53, timeoutMs = 2500) {
  return new Promise((resolve, reject) => {
    const sock = net.createConnection({ host, port });
    const timer = setTimeout(() => {
      sock.destroy();
      reject(new Error('DNS TCP timeout'));
    }, timeoutMs);
    const frame = Buffer.alloc(2 + pkt.length);
    frame.writeUInt16BE(pkt.length, 0);
    pkt.copy(frame, 2);
    const chunks = [];
    sock.on('data', (c) => chunks.push(c));
    sock.on('end', () => {
      clearTimeout(timer);
      const buf = Buffer.concat(chunks);
      resolve(buf.subarray(2));
    });
    sock.on('error', (err) => {
      clearTimeout(timer);
      reject(err);
    });
    sock.write(frame);
  });
}

test('E2E-D1: router.local resolves A -> 192.168.77.1 and AAAA -> empty NOERROR', { skip: !RUN_LIVE }, async () => {
  const aResp = await udpQuery(buildDnsQuery('router.local', 1, 0x1111));
  assert.equal(aResp.readUInt16BE(0), 0x1111);
  assert.equal(aResp[3] & 0x0f, 0); // NOERROR
  assert.equal(aResp.readUInt16BE(6), 1); // ANCOUNT=1

  const aaaaResp = await udpQuery(buildDnsQuery('router.local', 28, 0x1112));
  assert.equal(aaaaResp[3] & 0x0f, 0); // NOERROR
  assert.equal(aaaaResp.readUInt16BE(6), 0); // ANCOUNT=0 (never fake IPv4 in AAAA)
});

test('E2E-D2: blocked Sony/PSN update domain returns NXDOMAIN', { skip: !RUN_LIVE }, async () => {
  const resp = await udpQuery(buildDnsQuery('update.playstation.net', 1, 0x2222));
  assert.equal(resp[3] & 0x0f, 3); // NXDOMAIN
  assert.equal(resp.readUInt16BE(6), 0);
});

test('E2E-D3: TCP/53 RFC 7766 framing resolves router.local', { skip: !RUN_LIVE }, async () => {
  const resp = await tcpQuery(buildDnsQuery('router.local', 1, 0x3333));
  assert.equal(resp.readUInt16BE(0), 0x3333);
  assert.equal(resp[3] & 0x0f, 0);
  assert.equal(resp.readUInt16BE(6), 1);
});

test('E2E-D4: malformed UDP DNS packets do not wedge dns_proxy', { skip: !RUN_LIVE }, async () => {
  const sock = dgram.createSocket('udp4');
  const sendRaw = (buf) =>
    new Promise((resolve, reject) => {
      sock.send(buf, 53, DNS_HOST, (err) => (err ? reject(err) : resolve()));
    });
  try {
    /* Truncated 5-byte query */
    await sendRaw(Buffer.from([0x01, 0x02, 0x01, 0x00, 0x00]));
    /* Self-referencing compression pointer loop at offset 12 */
    const loop = Buffer.alloc(20, 0);
    loop[5] = 1;
    loop[12] = 0xc0;
    loop[13] = 0x0c;
    await sendRaw(loop);
  } finally {
    sock.close();
  }

  /* Normal query must still answer immediately */
  const resp = await udpQuery(buildDnsQuery('router.local', 1, 0x4444));
  assert.equal(resp.readUInt16BE(0), 0x4444);
  assert.equal(resp[3] & 0x0f, 0);
  assert.equal(resp.readUInt16BE(6), 1);
});
