import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { check } from './bash-guard.mjs';

const SCRIPT = fileURLToPath(new URL('./bash-guard.mjs', import.meta.url));

const denied = (cmd) => assert.notEqual(check(cmd), null, `expected deny: ${cmd}`);
const allowed = (cmd) => assert.equal(check(cmd), null, `expected allow: ${cmd}`);

test('pkill -f wine* is denied', () => {
  denied('pkill -f wine');
  denied('pkill -f wine64');
  denied('pkill -9 -f wine');
  denied('pkill -f "wine obh"');
});

test('pkill -f wineserver and pkill -x obh are allowed', () => {
  allowed('pkill -f wineserver');
  allowed('pkill -x obh');
});

test('ninja and cmake --build need -j1..-j4', () => {
  denied('ninja');
  denied('ninja -j8');
  denied('ninja -j 5');
  denied('cmake --build build');
  denied('cmake --build build -j 16');
  allowed('ninja -j4');
  allowed('ninja -j 4 -C build');
  allowed('cmake --build build --parallel 2');
  allowed('cmake --build build -j1');
});

test('make is denied only with uncapped -j', () => {
  allowed('make');
  allowed('make -j4');
  allowed('make -j 2 all');
  denied('make -j');
  denied('make -j8');
  denied('make -j 12');
});

test('git commit and push are denied, other git allowed', () => {
  denied('git commit -m "x"');
  denied('git push origin main');
  denied('git -C /tmp/x commit -m y');
  allowed('git status');
  allowed('git log');
});

test('jj and build script are allowed', () => {
  allowed('jj commit -m "x"');
  allowed('jj git push');
  allowed('node scripts/build.mjs --win');
});

test('segments are judged separately', () => {
  denied('echo hi && git commit -m x');
  denied('ls | ninja');
  denied('ls\nmake -j9');
  allowed('VAR=1 node scripts/build.mjs; jj st');
});

test('script denies Claude payload with exit 2', () => {
  const r = spawnSync(process.execPath, [SCRIPT], {
    input: JSON.stringify({ tool_input: { command: 'git push' } }),
    encoding: 'utf8',
  });
  assert.equal(r.status, 2);
  assert.match(r.stderr, /jj/);
});

test('script denies Antigravity payload with JSON decision and exit 0', () => {
  const r = spawnSync(process.execPath, [SCRIPT], {
    input: JSON.stringify({ toolCall: { args: { CommandLine: 'ninja' } } }),
    encoding: 'utf8',
  });
  assert.equal(r.status, 0);
  assert.equal(JSON.parse(r.stdout).decision, 'deny');
});

test('script allows a safe command silently; bad JSON fails open', () => {
  const ok = spawnSync(process.execPath, [SCRIPT], {
    input: JSON.stringify({ tool_input: { command: 'jj commit -m "x"' } }),
    encoding: 'utf8',
  });
  assert.equal(ok.status, 0);
  assert.equal(ok.stdout, '');
  const bad = spawnSync(process.execPath, [SCRIPT], { input: '{not json', encoding: 'utf8' });
  assert.equal(bad.status, 0);
});
