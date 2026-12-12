// node --test tools/trace/p9/wpn18.test.mjs   (WPN-18 / WPN-19 on a synthetic pair; one mutation per item must FAIL and name the tick)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { origRows, oursRows, compareAll } from './wpn18.mjs';
import { openExtra } from './lib.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'wpn18.mjs');
const POOLS = (80 + 6 + 32 + 4 + 120) * 40;
const RS = 56 + POOLS + 320;   // v2 record

// per tick: bullets, shells, missiles, flares, clip (pistol clip 15 at start)
const ORIG = [
  { bullets: 400, shells: 5, missiles: 10, flares: 0, clip: 15 },   // t0
  { bullets: 400, shells: 5, missiles: 10, flares: 0, clip: 15 },   // t1 defaults
  { bullets: 400, shells: 5, missiles: 10, flares: 0, clip: 15 },   // t2 Space: gun -> cannon
  { bullets: 400, shells: 4, missiles: 10, flares: 0, clip: 15 },   // t3 cannon fires
  { bullets: 500, shells: 20, missiles: 10, flares: 0, clip: 15 },  // t4 Space: cannon -> pistol; pickup bullets 400 -> 500, shells 4 -> 20
  { bullets: 500, shells: 20, missiles: 10, flares: 0, clip: 14 },  // t5 pistol fires
];
const WEAPON = [0, 0, 1, 1, 2, 2];

function extraBuf(rows) {
  const buf = Buffer.alloc(8 + RS * rows.length);
  buf.writeUInt32LE(0x58324842, 0); buf.writeUInt32LE(2, 4);
  rows.forEach((r, t) => {
    const o = 8 + t * RS;
    buf.writeUInt32LE(t, o);
    [['bullets', 8], ['shells', 12], ['missiles', 16], ['flares', 20], ['clip', 24]].forEach(([k, off]) => buf.writeInt32LE(r[k], o + off));
    buf.writeInt32LE(r.weapon ?? WEAPON[t], o + 36);
  });
  return buf;
}
// ours: trace[t].player; mut(trace) may change the copy before it is written
const oursJson = (mut = () => {}) => {
  const trace = ORIG.map((r, t) => ({ tick: t, player: { ...r, weapon: WEAPON[t], shield: 100 } }));
  mut(trace);
  return { header: {}, seed: 1, rng: [], trace };
};

function withDir(fn) {
  const dir = mkdtempSync(path.join(tmpdir(), 'wpn18-'));
  try { return fn(dir); } finally { rmSync(dir, { recursive: true, force: true }); }
}
function writePair(dir, mut, mutOrig = (b) => b) {
  const o = path.join(dir, 'extra.bin'), u = path.join(dir, 'ours.json');
  writeFileSync(o, mutOrig(extraBuf(ORIG))); writeFileSync(u, JSON.stringify(oursJson(mut)));
  return { o, u };
}
function runScript(o, u) { return spawnSync(process.execPath, [script, '--orig', o, '--ours', u], { encoding: 'utf8' }); }
function readOrig(file) { const X = openExtra(file); try { return origRows(X); } finally { X.close(); } }

test('synthetic original and ours: all three items pass (script exit 0)', () => withDir((dir) => {
  const { o, u } = writePair(dir);
  const items = compareAll(readOrig(o), oursRows(oursJson()));
  assert.ok(items.every((it) => it.pass), JSON.stringify(items.map((it) => [it.id, it.pass, it.reason])));
  const r = runScript(o, u);
  assert.equal(r.status, 0, r.stdout);
  assert.match(r.stdout, /WPN-19 \(3\) pickup over cap: PASS/);
}));

test('mutation WPN-18: ours weapon on tick 5 changed to gun must FAIL and name tick 5', () => withDir((dir) => {
  const { o, u } = writePair(dir, (tr) => { tr[5].player.weapon = 0; });
  const r = runScript(o, u);
  assert.equal(r.status, 1);
  assert.match(r.stdout, /WPN-18 \(1\) weapon cycling: FAIL/);
  assert.match(r.stdout, /^5 \| weapon \| 2 \| 0 \| FAIL/m);
}));

test('mutation WPN-19 default: ours missiles at tick 1 changed must FAIL and name tick 1', () => withDir((dir) => {
  const { o, u } = writePair(dir, (tr) => { tr[1].player.missiles = 9; });
  const r = runScript(o, u);
  assert.equal(r.status, 1);
  assert.match(r.stdout, /WPN-19 \(2\) default ammo at tick 1: FAIL/);
  assert.match(r.stdout, /^1 \| missiles \| 10 \| 9 \| FAIL/m);
}));

test('mutation WPN-19 pickup: ours bullets after the pickup tick 4 set to 600 must FAIL and name tick 4', () => withDir((dir) => {
  const { o, u } = writePair(dir, (tr) => { tr[4].player.bullets = 600; });
  const r = runScript(o, u);
  assert.equal(r.status, 1);
  assert.match(r.stdout, /WPN-19 \(3\) pickup over cap: FAIL/);
  assert.match(r.stdout, /^4 \| bullets \| 500 \| 600 \| FAIL/m);
}));

test('mutation WPN-18 (4): shifting extra.bin byte 36 on non-shot tick 2 must FAIL and name tick 2', () => withDir((dir) => {
  const { o, u } = writePair(dir, undefined, (buf) => { buf.writeInt32LE(2, 8 + 2 * RS + 36); return buf; });
  const r = runScript(o, u);
  assert.equal(r.status, 1);
  assert.match(r.stdout, /WPN-18 \(4\) weapon_mode per tick: FAIL/);
  assert.match(r.stdout, /^2 \| weapon_mode \| 2 \| 1 \| FAIL/m);
}));

test('--help exits 0 and prints usage', () => {
  const r = spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' });
  assert.equal(r.status, 0);
  assert.match(r.stdout, /--scenario/);
});
