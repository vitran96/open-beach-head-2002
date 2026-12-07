// node --test tools/trace/p9/wpn10.test.mjs   (WPN-10/11/20 cannon compare on a synthetic pair; each mutation must FAIL and name its item and tick)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync, mkdirSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { evaluate, oursShells, origShells, oursBarrel, origBarrel } from './wpn10.mjs';
import { open as openTicks, openExtra } from './lib.mjs';
import { tickRecordSize, ENTITY_STRIDE, TICK_PREFIX_SIZE } from '../layout.mjs';

const BARREL_SLOT = 24;

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'wpn10.mjs');
const N = 36;                                            // ticks 0..35
const RC = [36, 72, 60, 48, 36, 24, 12, 0];              // barrel offsets after the shot at tick 1 (derived-2026-11-26 D4)
const Z0 = -200;                                         // cannon model rest z
const barrelAt = (t) => (t >= 1 && t <= 8 ? RC[t - 1] : 0);
const shellSpans = [[2, 5], [32, 35]];                   // slot 0, held fire: 30 ticks apart
const shellPos = (t) => [1.5 * t, 800 - 4 * t, 265];

// ours.json: opts.spawn2 moves the second shell's birth, opts.endExtra keeps the first shell alive longer, opts.zBump adds to barrel z at one tick, opts.noBarrel drops the barrel entity
function oursJson(opts = {}) {
  const trace = [];
  for (let t = 0; t < N; t++) {
    const entities = [];
    shellSpans.forEach(([a0, a1], i) => {
      const a = i === 0 ? a0 : (opts.spawn2 ?? a0);
      const b = i === 0 ? a1 + (opts.endExtra ?? 0) : a1;
      if (t >= a && t <= b) entities.push({ slot: 0, kind: 'pshell', active: true, pos: shellPos(t - a) });
    });
    if (!opts.noBarrel) entities.push({ slot: BARREL_SLOT, kind: 'cannon', active: true, pos: [0, 0, Z0 + barrelAt(t) + (opts.zBump && opts.zBump[0] === t ? opts.zBump[1] : 0)] });
    trace.push({ tick: t, rng: 0, entities });
  }
  return { header: {}, seed: 1, rng: [], trace };
}
// original ticks.bin (v2 record size) and extra.bin (v1 record: 56 B globals + pools, shell pool after the 80-row bullet pool)
function ticksBuf() {
  const rs = tickRecordSize(2), buf = Buffer.alloc(28 + rs * N);
  buf.write('BH2T', 0, 'ascii'); buf.writeUInt32LE(2, 4);
  for (let t = 0; t < N; t++) {
    const r = 28 + t * rs;
    buf.writeUInt32LE(t, r + 0);
    const o = r + TICK_PREFIX_SIZE + BARREL_SLOT * ENTITY_STRIDE;
    buf.writeFloatLE(0, o + 0x5c); buf.writeFloatLE(0, o + 0x60); buf.writeFloatLE(Z0 + barrelAt(t), o + 0x64);
  }
  return buf;
}
function extraBuf() {
  const POOLS = (80 + 6 + 32 + 4 + 120) * 40, rs = 56 + POOLS;
  const buf = Buffer.alloc(8 + rs * N);
  buf.write('BH2X', 0, 'ascii'); buf.writeUInt32LE(1, 4);
  for (let t = 0; t < N; t++) {
    shellSpans.forEach(([a, b], i) => {
      if (t < a || t > b) return;
      const o = 8 + t * rs + 56 + 80 * 40 + 0 * 40;   // shell slot 0 (both spans reuse it)
      buf.writeInt32LE(1, o);
      shellPos(t - a).forEach((c, k) => buf.writeFloatLE(c, o + 12 + 4 * k));
    });
  }
  return buf;
}

function withDir(fn, ours = oursJson()) {
  const dir = mkdtempSync(path.join(tmpdir(), 'wpn10-'));
  try {
    const o = path.join(dir, 'orig'), f = path.join(dir, 'ours.json');
    mkdirSync(o, { recursive: true });
    writeFileSync(path.join(o, 'extra.bin'), extraBuf());
    writeFileSync(path.join(o, 'ticks.bin'), ticksBuf());
    writeFileSync(f, JSON.stringify(ours));
    return fn({ o, f });
  } finally { rmSync(dir, { recursive: true, force: true }); }
}
function facts(o, ours) {
  const X = openExtra(path.join(o, 'extra.bin'));
  const T = openTicks(path.join(o, 'ticks.bin'));
  try {
    return evaluate({ shells: origShells(X), barrel: origBarrel(T) }, { shells: oursShells(ours), barrel: oursBarrel(ours) });
  } finally { X.close(); T.close(); }
}

test('original readers: shell births 2 and 32 with 30-tick gap; barrel offsets 36,72,60..0 after tick 0', () => withDir(({ o }) => {
  const X = openExtra(path.join(o, 'extra.bin')), T = openTicks(path.join(o, 'ticks.bin'));
  try {
    assert.deepEqual(origShells(X).map((g) => [g.birth, g.end]), [[2, 5], [32, 35]]);
    const b = origBarrel(T);
    assert.deepEqual(b.slice(1, 9), RC);
    assert.equal(b[0], 0);
  } finally { X.close(); T.close(); }
}, oursJson()));

test('unmodified synthetic pair: all three items PASS and the script exits 0', () => withDir(({ o, f }) => {
  const r = facts(o, oursJson());
  assert.ok(r.items.every((it) => it.pass), JSON.stringify(r.items));
  const s = spawnSync(process.execPath, [script, '--orig', o, '--ours', f], { encoding: 'utf8' });
  assert.equal(s.status, 0, s.stdout);
  assert.match(s.stdout, /PASS \(1\) WPN-10/);
  assert.match(s.stdout, /PASS \(2\) WPN-20/);
  assert.match(s.stdout, /PASS \(3\) WPN-11/);
}, oursJson()));

test('mutation (1): second spawn one tick late FAILs item (1) and names tick 33', () => withDir(({ o, f }) => {
  const r = facts(o, oursJson({ spawn2: 33 }));
  assert.equal(r.items[0].pass, false);
  assert.match(r.items[0].detail, /t33/);
  const s = spawnSync(process.execPath, [script, '--orig', o, '--ours', f], { encoding: 'utf8' });
  assert.equal(s.status, 1);
  assert.match(s.stdout, /FAIL \(1\) WPN-10.*t32.*t33/);
}, oursJson({ spawn2: 33 })));

test('mutation (2): barrel z +5 at tick 3 FAILs item (2) and names tick 3', () => withDir(({ o }) => {
  const r = facts(o, oursJson({ zBump: [3, 5] }));
  assert.equal(r.items[1].pass, false);
  assert.match(r.items[1].detail, /tick 3\b/);
  assert.equal(r.items[0].pass, true);
}, oursJson({ zBump: [3, 5] })));

test('mutation (3): first shell lives 2 ticks longer FAILs item (3) and names tick 7', () => withDir(({ o }) => {
  const r = facts(o, oursJson({ endExtra: 2 }));
  assert.equal(r.items[2].pass, false);
  assert.match(r.items[2].detail, /ours t7\b/);
}, oursJson({ endExtra: 2 })));

test('barrel not in ours.json: item (2) FAILs as cannot compare, script exits 1', () => withDir(({ o, f }) => {
  const r = facts(o, oursJson({ noBarrel: true }));
  assert.equal(r.items[1].pass, false);
  assert.match(r.items[1].detail, /cannot compare/);
  const s = spawnSync(process.execPath, [script, '--orig', o, '--ours', f], { encoding: 'utf8' });
  assert.equal(s.status, 1);
  assert.match(s.stdout, /cannot compare \(2\)/);
}, oursJson({ noBarrel: true })));

test('--help exits 0', () => {
  const s = spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' });
  assert.equal(s.status, 0);
  assert.match(s.stdout, /--scenario/);
});
