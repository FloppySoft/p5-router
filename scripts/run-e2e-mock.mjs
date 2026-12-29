#!/usr/bin/env node
import { spawn } from 'node:child_process';
import { createMockRouter } from './mock-router.mjs';

const { server } = createMockRouter({ port: 0, adminPassword: 'test-password' });

await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
const { port } = server.address();
const target = `http://127.0.0.1:${port}`;

const child = spawn(
  process.execPath,
  ['--test', '--test-concurrency=1', 'test/e2e/api-auth.test.mjs', 'test/e2e/portal-and-links.test.mjs'],
  {
    stdio: 'inherit',
    env: {
      ...process.env,
      E2E_TARGET: target,
      E2E_ADMIN_PASSWORD: 'test-password',
      E2E_MOCK: '1',
    },
  }
);

const code = await new Promise((resolve) => {
  child.on('close', (status) => resolve(status ?? 1));
  child.on('error', () => resolve(1));
});

server.close();
process.exit(code);
