import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { decide, shape } from './stop-check.mjs';

const script = fileURLToPath(new URL('./stop-check.mjs', import.meta.url));

test('stop_hook_active allows stop even when dirty', () => {
  assert.equal(
    decide({ stopHookActive: true, diffStat: ' a.mjs | 2 +-\n', procs: ['obh (pid 1)'] }),
    null,
  );
});

test('clean tree and no procs allows stop', () => {
  assert.equal(decide({ stopHookActive: false, diffStat: '', procs: [] }), null);
  assert.equal(decide({ stopHookActive: false, diffStat: '\n', procs: [] }), null);
  assert.equal(decide({ stopHookActive: false, diffStat: '0 files changed, 0 insertions(+), 0 deletions(-)\n', procs: [] }), null);
});

test('dirty diff blocks and mentions commit', () => {
  const r = decide({ stopHookActive: false, diffStat: ' a.mjs | 2 +-\n', procs: [] });
  assert.match(r, /commit/i);
  assert.match(r, /a\.mjs/);
});

test('leftover process blocks and mentions the process', () => {
  const r = decide({ stopHookActive: false, diffStat: '', procs: ['obh (pid 42)'] });
  assert.match(r, /obh \(pid 42\)/);
});

test('script with stop_hook_active prints nothing and exits 0', () => {
  const r = spawnSync(process.execPath, [script], {
    input: '{"stop_hook_active":true}',
    encoding: 'utf8',
  });
  assert.equal(r.status, 0);
  assert.equal(r.stdout, '');
});

test('Antigravity payload with continuationActive prints nothing and exits 0', () => {
  const r = spawnSync(process.execPath, [script], {
    input: '{"hookEventName":"Stop","continuationActive":true,"cwd":"/tmp"}',
    encoding: 'utf8',
  });
  assert.equal(r.status, 0);
  assert.equal(r.stdout, '');
});

test('shape: Antigravity continues, Claude blocks', () => {
  assert.deepEqual(shape(true, 'x'), { decision: 'continue', reason: 'x' });
  assert.deepEqual(shape(false, 'x'), { decision: 'block', reason: 'x' });
});
