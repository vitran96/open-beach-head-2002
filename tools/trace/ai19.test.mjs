// node --test tools/trace/ai19.test.mjs   (AI-19 compare: real L32 s2 traces, plus a mutated ours trace that must fail)
import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync, writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const script = path.join(root, 'tools/trace/p9/ai19.mjs');
const oursFile = path.join(root, 'out/trace/lvl-32-s2/ours.json');
const origDir = path.join(root, 'out/trace/lvl-32-s2');
const haveData = existsSync(oursFile) && existsSync(path.join(origDir, 'extra.bin'));
const run = (ours) => spawnSync(process.execPath, [script, '--ours', ours, '--orig', origDir], { cwd: root, encoding: 'utf8' });

test('AI-19 ours vs orig on L32 s2 passes', { skip: !haveData && 'needs out/trace/lvl-32-s2 (tools/trace/ours.mjs recording + orig ticks)' }, () => {
  const r = run(oursFile);
  assert.equal(r.status, 0, r.stdout + r.stderr);
});

test('AI-19 fails when the kill is moved one tick later', { skip: !haveData && 'needs out/trace/lvl-32-s2' }, () => {
  const j = JSON.parse(readFileSync(oursFile, 'utf8'));
  assert.equal(j.trace[1505].enemy, 214);
  assert.equal(j.trace[1506].enemy, 204);
  j.trace[1506].enemy = 214;   // the 214 -> 204 drop now lands on t1507
  const dir = mkdtempSync(path.join(tmpdir(), 'ai19-'));
  try {
    const mutated = path.join(dir, 'ours.json');
    writeFileSync(mutated, JSON.stringify(j));
    const r = run(mutated);
    assert.notEqual(r.status, 0, 'mutated kill tick must fail');
    assert.match(r.stdout, /kill tick .*\| 1507 \| 1506 \| 1506 \| FAIL/);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
