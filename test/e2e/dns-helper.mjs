import dgram from 'node:dgram';

export function buildDnsQuery(name, qtype = 1, txId = 0x4242) {
  const hdr = Buffer.alloc(12);
  hdr.writeUInt16BE(txId, 0);
  hdr.writeUInt16BE(0x0100, 2); // RD=1
  hdr.writeUInt16BE(1, 4);      // QDCOUNT=1
  const labels = name
    .split('.')
    .map((l) => Buffer.concat([Buffer.from([l.length]), Buffer.from(l, 'ascii')]));
  const tail = Buffer.alloc(5);
  tail[0] = 0;
  tail.writeUInt16BE(qtype, 1);
  tail.writeUInt16BE(1, 3); // IN
  return Buffer.concat([hdr, ...labels, tail]);
}

export function udpDnsQuery(pkt, host, port = 53, timeoutMs = 2500, label = 'DNS UDP') {
  return new Promise((resolve, reject) => {
    const sock = dgram.createSocket('udp4');
    const timer = setTimeout(() => {
      sock.close();
      reject(new Error(`${label} timeout`));
    }, timeoutMs);
    sock.once('message', (msg) => {
      clearTimeout(timer);
      sock.close();
      resolve(msg);
    });
    sock.send(pkt, port, host, (err) => {
      if (err) {
        clearTimeout(timer);
        sock.close();
        reject(err);
      }
    });
  });
}
