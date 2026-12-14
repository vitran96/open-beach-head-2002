// node --test tools/trace/p9/rul12b.test.mjs   (RUL-12 crate ring compare on a synthetic pair; a 5th drop or a +1 tick must FAIL)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { origDrops, oursDrops, withRelink, compareRing, fourthRule, countdownResets, compareItem3, RING_BASE } from './rul12b.mjs';
import { open, openExtra } from './lib.mjs';
import { tickRecordSize, ENTITY_STRIDE, TICK_PREFIX_SIZE } from '../layout.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'rul12b.mjs');
const N = 100;
const RS = tickRecordSize(2);
const EXTRA_RS = 56 + (80 + 6 + 32 + 4 + 120) * 40;

// crate-ring: 8 drops of kind 3 (2x mdrop 4) wrapping ring keys 12..15 twice. Crates fall 10 units per tick.
const DROPS = [
  { kind: 3, key: 12, tick: 10, x: -400, z: 200 },
  { kind: 3, key: 13, tick: 20, x: -300, z: 200 },
  { kind: 3, key: 14, tick: 30, x: -200, z: 200 },
  { kind: 3, key: 15, tick: 40, x: -100, z: 200 },
  { kind: 3, key: 12, tick: 55, x: 400, z: -200 },
  { kind: 3, key: 13, tick: 65, x: 500, z: -200 },
  { kind: 3, key: 14, tick: 75, x: 600, z: -200 },
  { kind: 3, key: 15, tick: 85, x: 700, z: -200 },
];
const CD_SERIES = Array.from({ length: N }, (_, t) => (t < 10 ? 150 : t < 60 ? 150 - (t - 9) : 149 - (t - 60)));   // countdown runs 149..100, pickup at t=60 resets to 149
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
function traceFor(drops, cd = CD_SERIES) {
  return Array.from({ length: N }, (_, t) => ({ tick: t, countdown: cd[t], entities: [
    ...Array.from({ length: 16 }, (_, k) => current(drops, k, t)).map((d, k) => (d ? { slot: 218 + k, kind: 'crate', active: true, sub: d.kind, pos: [d.x, y(d, t), d.z] } : null)).filter(Boolean),
    { slot: 3, kind: 'tank', active: true, sub: 0, pos: [0, 0, 0] },
  ] }));
}
// v1 extra.bin with countdown in g[13] (byte offset 52)
function writeExtra(file, cd) {
  const buf = Buffer.alloc(8 + EXTRA_RS * cd.length);
  buf.write('BH2X', 0, 'ascii'); buf.writeUInt32LE(1, 4);
  cd.forEach((v, t) => {
    const r = 8 + t * EXTRA_RS;
    buf.writeUInt32LE(t, r);
    buf.writeInt32LE(v, r + 52);
  });
  writeFileSync(file, buf);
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
// writes ticks.bin, extra.bin and ours.json from the given drops/countdowns and runs the script on them
function runPair(dir, oursDropsList, { origCd = CD_SERIES, oursCd = CD_SERIES, extraArgs = [] } = {}) {
  const orig = path.join(dir, 'ticks.bin'), extra = path.join(dir, 'extra.bin'), ours = path.join(dir, 'ours.json');
  writeTicks(orig, framesFor(DROPS));
  if (origCd) writeExtra(extra, origCd);
  writeFileSync(ours, JSON.stringify({ header: {}, seed: 1, rng: [], trace: traceFor(oursDropsList, oursCd) }));
  return spawnSync(process.execPath, [script, '--orig', orig, '--ours', ours, ...extraArgs], { encoding: 'utf8' });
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

test('relink: drops 5..8 overwrite ring keys 12..15, same relink ticks in both', () => {
  const o = withRelink(origDrops(framesFor(DROPS)));
  const u = withRelink(oursDrops(traceFor(DROPS)));
  assert.equal(o.find((d) => d.key === 12 && d.tick === 10).relink, 55);
  assert.equal(u.find((d) => d.key === 12 && d.tick === 10).relink, 55);
  assert.ok(compareRing(o, u).every((r) => r.pass));
});

test('unmodified synthetic pair: items 1, 2, and 3 PASS and script exits 0', () => withDir((dir) => {
  const o = withRelink(origDrops(framesFor(DROPS)));
  const u = withRelink(oursDrops(traceFor(DROPS)));
  assert.equal(compareRing(o, u).length, 8);
  assert.ok(compareRing(o, u).every((r) => r.pass));
  assert.ok(fourthRule(o, u).every((r) => r.pass));
  const res = runPair(dir, DROPS);
  assert.equal(res.status, 0, res.stdout);
  assert.match(res.stdout, /item 1 crate ring slot per drop: PASS/);
  assert.match(res.stdout, /item 2 4th drop of one kind gives no new crate: PASS/);
  assert.match(res.stdout, /item 3 pickup restarts the level-end countdown on the same tick: PASS/);
}));

test('mutation: ours spawns the 2nd kind-3 crate one tick late, item 1 FAILs and names tick 21', () => withDir((dir) => {
  const bad = DROPS.map((d, i) => (i === 1 ? { ...d, tick: 21 } : d));
  const res = runPair(dir, bad);
  assert.match(res.stdout, /kind 3 drop 2 .*spawn 21 .*FAIL/);
  assert.match(res.stdout, /item 1 crate ring slot per drop: FAIL/);
  assert.equal(res.status, 1);
}));

test('fourthRule: requires equal counts and >= 5 (2x mdrop 4 wraps ring); 4 drops or mismatch FAILs', () => withDir((dir) => {
  const four = DROPS.slice(0, 4);
  assert.equal(fourthRule(four, four)[0].pass, false);
  const bad = [...DROPS, { kind: 3, key: 12, tick: 95, x: 1000, z: -1000 }];
  const res = runPair(dir, bad);
  assert.match(res.stdout, /item 2 4th drop of one kind gives no new crate: FAIL/);
  assert.match(res.stdout, /kind 3: drops orig 8, ours 9 \| FAIL/);
}));

test('item 3: openExtra reads g[13] countdown, --mode item3 ignores ring and checks countdown reset (rejecting 1->150 next_level)', () => withDir((dir) => {
  const extra = path.join(dir, 'extra.bin');
  writeExtra(extra, CD_SERIES);
  const X = openExtra(extra);
  try {
    assert.equal(X.g(X.rec(0)).countdown, 150);
    assert.equal(X.g(X.rec(59)).countdown, 100);
    assert.equal(X.g(X.rec(60)).countdown, 149);
  } finally { X.close(); }

  assert.deepEqual(countdownResets([150, 149, 100, 149, 148]), [{ tick: 3, before: 100, after: 149 }]);
  assert.deepEqual(countdownResets([150, 2, 1, 150, 149]), []);   // 1 -> 150 is next_level, not a pickup
  assert.equal(compareItem3([150, 100, 149], [150, 100, 149]).pass, true);
  assert.equal(compareItem3([150, 100, 149], [150, 100, 99]).pass, false);

  const ours = path.join(dir, 'ours.json');
  writeFileSync(ours, JSON.stringify({ trace: traceFor(DROPS.slice(0, 4), CD_SERIES) }));
  const pass = spawnSync(process.execPath, [script, '--mode', 'item3', '--extra', extra, '--ours', ours], { encoding: 'utf8' });
  assert.equal(pass.status, 0, pass.stdout);
  assert.match(pass.stdout, /item 3 .*PASS/);
  assert.doesNotMatch(pass.stdout, /item 1/);

  const noReset = Array.from({ length: N }, (_, t) => (t < 10 ? 150 : 150 - (t - 9)));
  const fail = runPair(dir, DROPS, { oursCd: noReset, extraArgs: ['--mode', 'item3'] });
  assert.equal(fail.status, 1);
  assert.match(fail.stdout, /item 3 .*FAIL/);
}));

test('--help exits 0; unknown flag or bad --mode exits 2', () => {
  assert.equal(spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' }).status, 0);
  assert.equal(spawnSync(process.execPath, [script, '--bogus'], { encoding: 'utf8' }).status, 2);
  assert.equal(spawnSync(process.execPath, [script, '--mode', 'bogus'], { encoding: 'utf8' }).status, 2);
});

test('missing original data exits 1 (missing = FAIL)', () => withDir((dir) => {
  const ours = path.join(dir, 'ours.json');
  writeFileSync(ours, JSON.stringify({ trace: traceFor(DROPS) }));
  const res = spawnSync(process.execPath, [script, '--orig', path.join(dir, 'nope.bin'), '--ours', ours], { encoding: 'utf8' });
  assert.equal(res.status, 1);
  assert.match(res.stdout, /missing data/);
}));
