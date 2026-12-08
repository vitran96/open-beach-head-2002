// node --test scripts/trace/run-ours.test.mjs   (argument parsing and exit codes only; no game run)
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { mkdtempSync, readdirSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { parseArgs, dropStubs } from './run-ours.mjs';

test('dropStubs: regular Level_NN go, symlinked levels and other files stay', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'dropstubs-'));
  try {
    writeFileSync(path.join(dir, 'Level_82'), 'stub');
    writeFileSync(path.join(dir, 'Level_81'), 'stub');
    writeFileSync(path.join(dir, 'tank-shot.bh2i'), 'in');
    symlinkSync(path.join(dir, 'tank-shot.bh2i'), path.join(dir, 'Level_56'));
    dropStubs(dir);
    assert.deepEqual(readdirSync(dir).sort(), ['Level_56', 'tank-shot.bh2i']);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});

const script = fileURLToPath(new URL('./run-ours.mjs', import.meta.url));

test('parseArgs: scenario and seed, seed defaults to 1', () => {
  assert.deepEqual(parseArgs(['wpn-cycle']), { name: 'wpn-cycle', seed: 1 });
  assert.deepEqual(parseArgs(['wpn-cycle', '--seed', '2']), { name: 'wpn-cycle', seed: 2 });
  assert.deepEqual(parseArgs(['--seed', '3', 'wpn-cap']), { name: 'wpn-cap', seed: 3 });
});

test('parseArgs: bad input is an error, --help is help', () => {
  assert.ok(parseArgs([]).error);
  assert.ok(parseArgs(['a', 'b']).error);
  assert.ok(parseArgs(['a', '--seed', '0']).error);
  assert.ok(parseArgs(['a', '--seed', 'x']).error);
  assert.ok(parseArgs(['a', '--seed']).error);
  assert.deepEqual(parseArgs(['--help']), { help: true });
});

test('unknown scenario exits 2 before any game starts', () => {
  const r = spawnSync(process.execPath, [script, 'no-such-scenario'], { encoding: 'utf8' });
  assert.equal(r.status, 2, r.stderr);
  assert.match(r.stderr, /unknown scenario no-such-scenario/);
});

test('--help exits 0 and lists scenarios', () => {
  const r = spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' });
  assert.equal(r.status, 0);
  assert.match(r.stdout, /wpn-cannon/);
});
