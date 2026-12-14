// node --test tools/trace/p9/wpn16.test.mjs   (WPN-16 projectile impact compare on synthetic pairs across all 4 kinds)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { evaluate, origProjectiles, oursProjectiles } from './wpn16.mjs';
import { open as openTicks } from './lib.mjs';
import { tickRecordSize, ENTITY_STRIDE, TICK_PREFIX_SIZE } from '../layout.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'wpn16.mjs');

function makeTicksBuf(n, entsFn) {
  const rs = tickRecordSize(2), buf = Buffer.alloc(28 + rs * n);
  buf.write('BH2T', 0, 'ascii'); buf.writeUInt32LE(2, 4);
  for (let t = 0; t < n; t++) {
    const r = 28 + t * rs;
    buf.writeUInt32LE(t, r);
    for (let s = 0; s < 650; s++) buf.writeInt32LE(-1, r + TICK_PREFIX_SIZE + s * ENTITY_STRIDE + 12);
    for (const e of entsFn(t)) {
      const o = r + TICK_PREFIX_SIZE + e.slot * ENTITY_STRIDE;
      buf.writeInt32LE(e.active ?? 1, o);
      buf.writeInt32LE(e.parent ?? -1, o + 12);
      buf.writeFloatLE(e.pos[0], o + 0x5c);
      buf.writeFloatLE(e.pos[1], o + 0x60);
      buf.writeFloatLE(e.pos[2], o + 0x64);
    }
  }
  return buf;
}

function makeOurs(n, entsFn) {
  return {
    trace: Array.from({ length: n }, (_, t) => ({
      tick: t,
      entities: entsFn(t).map((e) => ({ slot: e.slot, kind: e.kind, active: true, ...(e.sub !== undefined ? { sub: e.sub } : {}), pos: e.pos })),
    })),
  };
}

function withDir(fn) {
  const dir = mkdtempSync(path.join(tmpdir(), 'wpn16-'));
  try { return fn(dir); } finally { rmSync(dir, { recursive: true, force: true }); }
}

function evalPair(dir, ticksBuf, oursJson, kind) {
  const tf = path.join(dir, 'ticks.bin'), uf = path.join(dir, 'ours.json');
  writeFileSync(tf, ticksBuf);
  writeFileSync(uf, JSON.stringify(oursJson));
  const T = openTicks(tf);
  try {
    return { tf, uf, res: evaluate(origProjectiles(T, kind), oursProjectiles(oursJson, kind), kind) };
  } finally { T.close(); }
}

test('all four projectile kinds PASS on unmodified synthetic pairs (incl. slot reuse and APC3 parent >= 0)', () => withDir((dir) => {
  // 1. missile: 0x1d6 t2..5, 0x1d7 t4..7
  {
    const n = 10;
    const orig = makeTicksBuf(n, (t) => [
      ...(t >= 2 && t <= 5 ? [{ slot: 0x1d6, pos: [100, 800 - 150 * (t - 2), 280 * (t - 2)] }] : []),
      ...(t >= 4 && t <= 7 ? [{ slot: 0x1d7, pos: [-100, 800 - 150 * (t - 4), 280 * (t - 4)] }] : []),
    ]);
    const ours = makeOurs(n, (t) => [
      ...(t >= 2 && t <= 5 ? [{ slot: 218, kind: 'missile', pos: [100, 800 - 150 * (t - 2), 280 * (t - 2)] }] : []),
      ...(t >= 4 && t <= 7 ? [{ slot: 219, kind: 'missile', pos: [-100, 800 - 150 * (t - 4), 280 * (t - 4)] }] : []),
    ]);
    const { tf, uf, res } = evalPair(dir, orig, ours, 'missile');
    assert.equal(res.pass, true, res.detail);
    assert.equal(res.rows.length, 2);
    const s = spawnSync(process.execPath, [script, '--scenario', 'wpn-missile-sold', '--orig', tf, '--ours', uf], { encoding: 'utf8' });
    assert.equal(s.status, 0, s.stdout);
    assert.match(s.stdout, /PASS WPN-16 \(missile\): 2\/2/);
  }
  // 2. bomb: orig uses ring slots 0x1f0, 0x1f1; ours reuses slot 218 on consecutive ticks t5 -> t6 with > 500 jump
  {
    const n = 12;
    const orig = makeTicksBuf(n, (t) => [
      ...(t >= 1 && t <= 5 ? [{ slot: 0x1f0, pos: [500 + 200 * (t - 1), 2200 - 100 * (t - 1), 300] }] : []),
      ...(t >= 6 && t <= 9 ? [{ slot: 0x1f1, pos: [4000 + 200 * (t - 6), 2400 - 100 * (t - 6), -800] }] : []),
    ]);
    const ours = makeOurs(n, (t) => [
      ...(t >= 1 && t <= 5 ? [{ slot: 218, kind: 'bomb', pos: [500 + 200 * (t - 1), 2200 - 100 * (t - 1), 300] }] : []),
      ...(t >= 6 && t <= 9 ? [{ slot: 218, kind: 'bomb', pos: [4000 + 200 * (t - 6), 2400 - 100 * (t - 6), -800] }] : []),
    ]);
    const { res } = evalPair(dir, orig, ours, 'bomb');
    assert.equal(res.pass, true, res.detail);
    assert.equal(res.rows.length, 2);
  }
  // 3. cobra: orig 0x1e0, ours erocket sub=0
  {
    const n = 8;
    const orig = makeTicksBuf(n, (t) => (t >= 2 && t <= 6 ? [{ slot: 0x1e0, pos: [-2000 + 280 * (t - 2), 300, 50] }] : []));
    const ours = makeOurs(n, (t) => (t >= 2 && t <= 6 ? [{ slot: 218, kind: 'erocket', sub: 0, pos: [-2000 + 280 * (t - 2), 300, 50] }] : []));
    const { res } = evalPair(dir, orig, ours, 'cobra');
    assert.equal(res.pass, true, res.detail);
  }
  // 4. apc3: orig 0x1d8 sits parented (parent=109) t1..3, fires (parent=-1) t4..7; ours erocket sub=1
  {
    const n = 10;
    const orig = makeTicksBuf(n, (t) => {
      if (t >= 1 && t <= 3) return [{ slot: 0x1d8, parent: 109, pos: [-48, 0, 65] }];
      if (t >= 4 && t <= 7) return [{ slot: 0x1d8, parent: -1, pos: [1000 - 280 * (t - 4), 250, 200] }];
      return [];
    });
    const ours = makeOurs(n, (t) => (t >= 4 && t <= 7 ? [{ slot: 0x1d8, kind: 'erocket', sub: 1, pos: [1000 - 280 * (t - 4), 250, 200] }] : []));
    const { res } = evalPair(dir, orig, ours, 'apc3');
    assert.equal(res.pass, true, res.detail);
    assert.equal(res.rows.length, 1);
  }
}));

test('1-tick and 1-unit boundary PASSes; 2-tick or >1-unit mismatch FAILs and names tick/dist', () => withDir((dir) => {
  const n = 10;
  const orig = makeTicksBuf(n, (t) => (t >= 2 && t <= 5 ? [{ slot: 0x1d6, pos: [100, 200, 300] }] : []));
  // boundary: 1 tick later (t6) and 1.0 unit away -> PASS
  const okOurs = makeOurs(n, (t) => (t >= 2 && t <= 6 ? [{ slot: 218, kind: 'missile', pos: t === 6 ? [101, 200, 300] : [100, 200, 300] }] : []));
  assert.equal(evalPair(dir, orig, okOurs, 'missile').res.pass, true);

  // 2 ticks late (t7) -> FAIL naming t5 vs t7
  const lateOurs = makeOurs(n, (t) => (t >= 2 && t <= 7 ? [{ slot: 218, kind: 'missile', pos: [100, 200, 300] }] : []));
  const r1 = evalPair(dir, orig, lateOurs, 'missile').res;
  assert.equal(r1.pass, false);
  assert.match(r1.detail, /orig t5 vs ours t7/);

  // >1 unit off -> FAIL naming dist
  const farOurs = makeOurs(n, (t) => (t >= 2 && t <= 5 ? [{ slot: 218, kind: 'missile', pos: t === 5 ? [102.5, 200, 300] : [100, 200, 300] }] : []));
  const r2 = evalPair(dir, orig, farOurs, 'missile').res;
  assert.equal(r2.pass, false);
  assert.match(r2.detail, /dist 2\.500/);
}));

test('missing ours trace array or empty/missing orig data FAILs with exit 1', () => withDir((dir) => {
  const tf = path.join(dir, 'ticks.bin'), uf = path.join(dir, 'ours.json');
  writeFileSync(tf, makeTicksBuf(5, () => []));
  writeFileSync(uf, JSON.stringify({ header: {}, seed: 1, rng: [0, 1, 2, 3, 4] }));
  const s1 = spawnSync(process.execPath, [script, '--scenario', 'cobra', '--orig', tf, '--ours', uf], { encoding: 'utf8' });
  assert.equal(s1.status, 1);
  assert.match(s1.stdout, /FAIL WPN-16 \(cobra\): ours\.json missing or has no trace array/);

  writeFileSync(uf, JSON.stringify(makeOurs(5, () => [])));
  const s2 = spawnSync(process.execPath, [script, '--scenario', 'apc3', '--orig', tf, '--ours', uf], { encoding: 'utf8' });
  assert.equal(s2.status, 1);
  assert.match(s2.stdout, /FAIL WPN-16 \(apc3\): no apc3 projectiles in either trace/);
}));

test('--help exits 0; missing scenario exits 2', () => {
  const h = spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' });
  assert.equal(h.status, 0);
  assert.match(h.stdout, /--scenario/);
  assert.equal(spawnSync(process.execPath, [script], { encoding: 'utf8' }).status, 2);
});
