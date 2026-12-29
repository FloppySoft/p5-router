import assert from 'node:assert/strict';
import net from 'node:net';
import test from 'node:test';

const RUN_LIVE = process.env.E2E_LIVE === '1';

function tcpConnectBlocked(host, port, timeoutMs = 2000) {
  return new Promise((resolve) => {
    const sock = net.createConnection({ host, port });
    const timer = setTimeout(() => {
      sock.destroy();
      resolve(true); // Dropped / timed out
    }, timeoutMs);
    sock.on('connect', () => {
      clearTimeout(timer);
      sock.destroy();
      resolve(false); // Connected = NOT blocked!
    });
    sock.on('error', () => {
      clearTimeout(timer);
      resolve(true); // Rejected = blocked
    });
  });
}

test('E2E-F1: DoT (TCP/853) is blocked', { skip: !RUN_LIVE }, async () => {
  assert.equal(await tcpConnectBlocked('1.1.1.1', 853), true);
  assert.equal(await tcpConnectBlocked('8.8.8.8', 853), true);
});

test('E2E-F2: external DNS (TCP/53 to 8.8.8.8) is blocked/intercepted', { skip: !RUN_LIVE }, async () => {
  assert.equal(await tcpConnectBlocked('8.8.8.8', 53), true);
});

test('E2E-F3: upstream RFC1918 home LAN (192.168.1.1:80) is unreachable', { skip: !RUN_LIVE }, async () => {
  assert.equal(await tcpConnectBlocked('192.168.1.1', 80), true);
});
