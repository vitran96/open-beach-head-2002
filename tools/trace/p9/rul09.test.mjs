// node --test tools/trace/p9/rul09.test.mjs   (RUL-09 ENEMY compare on synthetic pairs; mutations must FAIL and name the tick)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'rul09.mjs');
const POOLS = (80 + 6 + 32 + 4 + 120) * 40;
const RS = 56 + POOLS;   // v1 extra.bin record; ENEMY is the float at +32, tick at +0

// synthetic original extra.bin: one record per tick, only tick and enemy are filled
function extraBuf(enemy) {
  const buf = Buffer.alloc(8 + RS * enemy.length);
  buf.writeUInt32LE(0x58324842, 0); buf.writeUInt32LE(1, 4);   // "BH2X", version 1
  enemy.forEach((e, t) => { const r = 8 + t * RS; buf.writeUInt32LE(t, r); buf.writeFloatLE(e, r + 32); });
  return buf;
}
// synthetic ours.json with a trace[] carrying enemy per tick
const oursJson = (enemy) => ({ header: {}, seed: 1, rng: [], trace: enemy.map((e, tick) => ({ tick, enemy: e })) });

// 9 -> 8 is a -1 (soldier killed) at tick 3; 8 -> 2 is a -6 (CH53 killed in flight) at tick 7
const BASE = [9, 9, 9, 8, 8, 8, 8, 2, 2, 2];

function withPair(origEnemy, oursEnemy, fn) {
  const dir = mkdtempSync(path.join(tmpdir(), 'rul09-'));
  try {
    const orig = path.join(dir, 'extra.bin'), ours = path.join(dir, 'ours.json');
    writeFileSync(orig, extraBuf(origEnemy));
    writeFileSync(ours, JSON.stringify(oursJson(oursEnemy)));
    return fn({ orig, ours });
  } finally { rmSync(dir, { recursive: true, force: true }); }
}
const run = (args) => spawnSync(process.execPath, [script, ...args], { encoding: 'utf8' });

test('unmodified synthetic pair: all three items PASS, exit 0, change list printed per side', () => {
  withPair(BASE, [...BASE], ({ orig, ours }) => {
    const r = run(['--orig', orig, '--ours', ours]);
    assert.equal(r.status, 0, r.stdout + r.stderr);
    assert.match(r.stdout, /ENEMY changes orig: t3 9->8 \(-1\), t7 8->2 \(-6\)/);
    assert.match(r.stdout, /item 1 PASS/);
    assert.match(r.stdout, /item 2 PASS: .*\[7\]/);
    assert.match(r.stdout, /item 3 PASS: .*\[3\]/);
  });
});

test('CH53 -6 moved one tick later on ours: item 2 FAILs and names tick 7 and 8', () => {
  const moved = [9, 9, 9, 8, 8, 8, 8, 8, 2, 2];
  withPair(BASE, moved, ({ orig, ours }) => {
    const r = run(['--orig', orig, '--ours', ours]);
    assert.equal(r.status, 1);
    assert.match(r.stdout, /item 2 FAIL: .*first difference at tick 7 \(orig\) \/ 8 \(ours\)/);
    assert.match(r.stdout, /item 3 PASS/);
  });
});

test('soldier -1 moved one tick later on ours: item 3 FAILs and names tick 3 and 4', () => {
  const moved = [9, 9, 9, 9, 8, 8, 8, 2, 2, 2];
  withPair(BASE, moved, ({ orig, ours }) => {
    const r = run(['--orig', orig, '--ours', ours]);
    assert.equal(r.status, 1);
    assert.match(r.stdout, /item 3 FAIL: .*first difference at tick 3 \(orig\) \/ 4 \(ours\)/);
    assert.match(r.stdout, /item 2 PASS/);
  });
});

test('no -6 event on either side: item 2 FAILs (nothing verified), not a pass', () => {
  const flat = [9, 9, 9, 8, 8, 8, 8, 8, 8, 8];
  withPair(flat, [...flat], ({ orig, ours }) => {
    const r = run(['--orig', orig, '--ours', ours]);
    assert.equal(r.status, 1);
    assert.match(r.stdout, /item 2 FAIL: .*nothing to verify/);
  });
});

test('--help exits 0 and prints the usage header', () => {
  const r = run(['--help']);
  assert.equal(r.status, 0);
  assert.match(r.stdout, /RUL-09: CH53 ENEMY weight/);
});

test('missing original file is FAIL (exit 1), not an exception; bad usage exits 2', () => {
  const r = run(['--orig', '/nonexistent/extra.bin', '--ours', '/nonexistent/ours.json']);
  assert.equal(r.status, 1);
  assert.match(r.stdout, /item 1 FAIL: missing data/);
  assert.equal(run(['--scenario']).status, 2);
});
