#!/usr/bin/env node
/**
 * Serves `_site/` locally on http://localhost:8000 so the ESP Web Tools
 * flasher can be tested via Web Serial (which works on localhost without HTTPS).
 */
import { existsSync, readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { extname, join, resolve } from 'node:path';

const PORT = Number(process.env.PORT || 8000);
const SITE_DIR = resolve(process.cwd(), '_site');

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.svg': 'image/svg+xml',
  '.png': 'image/png',
  '.bin': 'application/octet-stream',
};

if (!existsSync(SITE_DIR)) {
  console.error('[serve-flasher] Missing _site/. Run `node scripts/prepare-release.mjs` first.');
  process.exit(1);
}

const server = createServer((req, res) => {
  const rawPath = (req.url || '/').split('?')[0];
  const rel = rawPath === '/' ? 'index.html' : rawPath.replace(/^\/+/, '');
  const full = resolve(SITE_DIR, rel);
  if (!full.startsWith(SITE_DIR + '/') && full !== join(SITE_DIR, 'index.html')) {
    res.writeHead(403);
    return res.end('Forbidden');
  }
  if (!existsSync(full)) {
    res.writeHead(404);
    return res.end('Not found');
  }
  res.writeHead(200, {
    'Content-Type': MIME[extname(full).toLowerCase()] || 'application/octet-stream',
    'Cache-Control': 'no-store',
  });
  res.end(readFileSync(full));
});

server.listen(PORT, '127.0.0.1', () => {
  console.log(`[serve-flasher] Serving _site/ at http://localhost:${PORT}/ (Ctrl+C to stop)`);
});
