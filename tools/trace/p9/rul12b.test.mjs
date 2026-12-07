// node --test tools/trace/p9/rul12b.test.mjs   (RUL-12 crate ring compare on a synthetic pair; a 5th drop or a +1 tick must FAIL)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { origDrops, oursDrops, withRelink, compareRing, fourthRule, RING_BASE } from './rul12b.mjs';
import { open } from './lib.mjs';
import { tickRecordSize, ENTITY_STRIDE, TICK_PREFIX_SIZE } from '../layout.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'rul12b.mjs');
const N = 100;
const RS = tickRecordSize(2);

// crate drops: kind 3 four times (ring keys 12..15), kind 1 once (key 4). Crates fall 10 units per tick.
const DROPS = [
  { kind: 3, key: 12, tick: 10, x: -400, z: 200 },
  { kind: 3, key: 13, tick: 30, x: -300, z: 200 },
  { kind: 3, key: 14, tick: 50, x: -200, z: 200 },
  { kind: 3, key: 15, tick: 70, x: -100, z: 200 },
  { kind: 1, key: 4, tick: 90, x: 600, z: -300 },
];
const y = (d, t) => 5000 - 10 * (t - d.tick);

// the newest drop into ring key k at or before tick t (a later drop overwrites the key)
const current = (drops, k, t) => drops.filter((x) => x.key === k && x.tick <= t).at(-1);
// frames for the original: frames[t][key] = { active, pos }
function framesFor(drops) {
  return Array.from({ length: N }, (_, t) => Array.from({ length: 16 }, (_, k) => {
    const d = current(drops, k, t);
    return d ? { active: true, pos: [d.x, y(d, t), d.z] } : { active: false, pos: [0, 0, 0] };
  }));
}
// ours trace rows: one crate entity per ring key (ours slot 218 + key), sub = kind; plus a tank that must be ignored
function traceFor(drops) {
  return Array.from({ length: N }, (_, t) => ({ tick: t, entities: [
    ...Array.from({ length: 16 }, (_, k) => current(drops, k, t)).map((d, k) => (d ? { slot: 218 + k, kind: 'crate', active: true, sub: d.kind, pos: [d.x, y(d, t), d.z] } : null)).filter(Boolean),
    { slot: 3, kind: 'tank', active: true, sub: 0, pos: [0, 0, 0] },
  ] }));
}
// ticks.bin in the real layout: 28-byte header, v2 records, only the 16 ring entities written
function writeTicks(file, frames) {
  const buf = Buffer.alloc(28 + RS * frames.length);
  buf.write('BH2T', 0, 'ascii'); buf.writeUInt32LE(2, 4);
  frames.forEach((row, t) => {
    const r = 28 + t * RS;
    buf.writeUInt32LE(t, r);
    row.forEach((e, k) => {
      if (!e.active) return;
      const b = r + TICK_PREFIX_SIZE + (RING_BASE + k) * ENTITY_STRIDE;
      buf.writeInt32LE(1, b);
      buf.writeFloatLE(e.pos[0], b + 0x5c); buf.writeFloatLE(e.pos[1], b + 0x60); buf.writeFloatLE(e.pos[2], b + 0x64);
    });
  });
  writeFileSync(file, buf);
}
function withDir(fn) {
  const dir = mkdtempSync(path.join(tmpdir(), 'rul12b-'));
  try { return fn(dir); } finally { rmSync(dir, { recursive: true, force: true }); }
}
// writes an original ticks.bin and an ours.json from the given drops (ours may be mutated) and runs the script on them
function runPair(dir, oursDropsList) {
  const orig = path.join(dir, 'ticks.bin'), ours = path.join(dir, 'ours.json');
  writeTicks(orig, framesFor(DROPS));
  writeFileSync(ours, JSON.stringify({ header: {}, seed: 1, rng: [], trace: traceFor(oursDropsList) }));
  return spawnSync(process.execPath, [script, '--orig', orig, '--ours', ours], { encoding: 'utf8' });
}

test('original ring drops: kind, key, spawn tick; ours: same drops in drop order', () => withDir((dir) => {
  const f = path.join(dir, 'ticks.bin'); writeTicks(f, framesFor(DROPS));
  const T = open(f);
  let o;
  try { o = origDrops(Array.from({ length: T.n }, (_, t) => { const r = T.tick(t); return Array.from({ length: 16 }, (_, k) => { const e = T.ent(r, RING_BASE + k); return { active: e.active > 0, pos: [e.x, e.y, e.z] }; }); })); }
  finally { T.close(); }
  assert.deepEqual(o.map((d) => [d.kind, d.key, d.tick]), DROPS.map((d) => [d.kind, d.key, d.tick]));
  const u = oursDrops(traceFor(DROPS));
  assert.deepEqual(u.map((d) => [d.kind, d.key, d.tick]), DROPS.map((d) => [d.kind, d.key, d.tick]));
}));

test('relink: a fifth drop into a kind overwrites the oldest of that ring key, same tick in both', () => {
  const five = [...DROPS.slice(0, 4), { kind: 3, key: 12, tick: 95, x: 1000, z: -1000 }];
  const o = withRelink(origDrops(framesFor(five)));
  const u = withRelink(oursDrops(traceFor(five)));
  assert.equal(o.find((d) => d.key === 12 && d.tick === 10).relink, 95);
  assert.equal(u.find((d) => d.key === 12 && d.tick === 10).relink, 95);
  assert.ok(compareRing(o, u).every((r) => r.pass));
});

test('unmodified synthetic pair: item 1 and item 2 pass (script exits 1 only because item 3 cannot be compared)', () => withDir((dir) => {
  const o = withRelink(origDrops(framesFor(DROPS)));
  const u = withRelink(oursDrops(traceFor(DROPS)));
  assert.equal(compareRing(o, u).length, 5);
  assert.ok(compareRing(o, u).every((r) => r.pass));
  assert.ok(fourthRule(o, u).every((r) => r.pass));
  const res = runPair(dir, DROPS);
  assert.equal(res.status, 1, res.stdout);
  assert.match(res.stdout, /item 1 crate ring slot per drop: PASS/);
  assert.match(res.stdout, /item 2 4th drop of one kind gives no new crate: PASS/);
  assert.match(res.stdout, /item 3 .*FAIL \(cannot compare/);
}));

test('mutation: ours spawns the 2nd kind-3 crate one tick late, item 1 FAILs and names tick 31', () => withDir((dir) => {
  const bad = DROPS.map((d, i) => (i === 1 ? { ...d, tick: 31 } : d));
  const res = runPair(dir, bad);
  assert.match(res.stdout, /kind 3 drop 2 .*spawn 31 .*FAIL/);
  assert.match(res.stdout, /item 1 crate ring slot per drop: FAIL/);
  assert.equal(res.status, 1);
}));

test('mutation: ours has a fifth drop of kind 3, item 2 FAILs (more than 4 crates of the kind)', () => withDir((dir) => {
  const bad = [...DROPS, { kind: 3, key: 12, tick: 95, x: 1000, z: -1000 }];
  const res = runPair(dir, bad);
  assert.match(res.stdout, /item 2 4th drop of one kind gives no new crate: FAIL/);
  assert.match(res.stdout, /kind 3: drops orig 4, ours 5 \| FAIL/);
}));

test('--help exits 0; unknown flag exits 2', () => {
  assert.equal(spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' }).status, 0);
  assert.equal(spawnSync(process.execPath, [script, '--bogus'], { encoding: 'utf8' }).status, 2);
});

test('missing original data exits 1 (missing = FAIL)', () => withDir((dir) => {
  const ours = path.join(dir, 'ours.json');
  writeFileSync(ours, JSON.stringify({ trace: traceFor(DROPS) }));
  const res = spawnSync(process.execPath, [script, '--orig', path.join(dir, 'nope.bin'), '--ours', ours], { encoding: 'utf8' });
  assert.equal(res.status, 1);
  assert.match(res.stdout, /missing data/);
}));
