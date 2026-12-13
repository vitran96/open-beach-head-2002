// node --test tools/trace/p9/rul07.test.mjs   (RUL-07 pause compare on a synthetic pair; each mutation must FAIL and name its item and tick)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { tickRecordSize } from '../layout.mjs';
import { spanOf } from './rul07.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'rul07.mjs');
const N = 230;
// tick value of record i: 0..200 advance, 201..205 repeat 200 (paused), 206.. resume at 201. Everything else is a function of this value.
const g = (i) => (i <= 200 ? i : i <= 205 ? 200 : i - 5);
const TANK = 0x25, APC = 0x49;   // kinds tank (state 1 = GU_SPAWN) and apc1 (state 0 = APC_PARKED)
const pos = (i) => [2 * g(i), 5, 0];

// original ticks.bin, record v1 layout: u32 tick, u32 rng, entity table (132 B stride), state table (124 B stride)
function origBuf(extraSlots = []) {
  const rs = tickRecordSize(1), buf = Buffer.alloc(28 + rs * N);
  buf.write('BH2T', 0, 'ascii'); buf.writeUInt32LE(1, 4); buf.writeUInt32LE(132, 8); buf.writeUInt32LE(650, 12); buf.writeUInt32LE(124, 16); buf.writeUInt32LE(650, 20);
  for (let i = 0; i < N; i++) {
    const r = 28 + i * rs, p = pos(i);
    buf.writeUInt32LE(g(i), r); buf.writeUInt32LE(1000 + g(i), r + 4);
    const e = r + 8 + TANK * 132;
    buf.writeInt32LE(1, e); p.forEach((c, k) => buf.writeFloatLE(c, e + 0x5c + 4 * k));
    const a = r + 8 + APC * 132;
    buf.writeInt32LE(1, a); [-50, 0, g(i)].forEach((c, k) => buf.writeFloatLE(c, a + 0x5c + 4 * k));
    for (const s of extraSlots) buf.writeInt32LE(1, r + 8 + s * 132);
    buf.writeInt32LE(1, r + 8 + 650 * 132 + TANK * 124);   // tank state 1
    buf.writeInt32LE(0, r + 8 + 650 * 132 + APC * 124);    // apc state 0
  }
  return buf;
}

function oursObj() {
  return { header: {}, seed: 1, rng: [], trace: Array.from({ length: N }, (_, i) => ({
    tick: g(i), rng: 1000 + g(i), entities: [
      { slot: TANK, kind: 'tank', active: true, state: 1, pos: pos(i), yaw: 0 },
      { slot: APC, kind: 'apc1', active: true, state: 0, pos: [-50, 0, g(i)], yaw: 0 },
    ],
  })) };
}

function withFiles(fn, mutate = (x) => x) {
  const dir = mkdtempSync(path.join(tmpdir(), 'rul07-'));
  try {
    const o = path.join(dir, 'ticks.bin'), u = path.join(dir, 'ours.json');
    writeFileSync(o, origBuf());
    writeFileSync(u, JSON.stringify(mutate(oursObj())));
    return fn(o, u);
  } finally { rmSync(dir, { recursive: true, force: true }); }
}
const run = (o, u) => spawnSync(process.execPath, [script, '--orig', o, '--ours', u, '--pause-tick', '200'], { encoding: 'utf8' });

test('unmodified synthetic pair passes all three items (exit 0)', () => withFiles((o, u) => {
  const r = run(o, u);
  assert.equal(r.status, 0, r.stdout + r.stderr);
  for (const id of [1, 2, 3]) assert.match(r.stdout, new RegExp(`\\(${id}\\) PASS`));
  assert.match(r.stdout, /shot-pixel equality/);
}));

test('mutation item 1: ours pause one record shorter FAILs (1) and names both spans', () => withFiles((o, u) => {
  const r = run(o, u);
  assert.equal(r.status, 1);
  assert.match(r.stdout, /\(1\) FAIL[^\n]*ticks 200\.\.200 \(5 records\)[^\n]*ticks 200\.\.200 \(3 records\)/);
}, (x) => { x.trace[204].tick = 201; return x; }));

test('mutation item 2: ours tank moves inside the span FAILs (2) at tick 200', () => withFiles((o, u) => {
  const r = run(o, u);
  assert.equal(r.status, 1);
  assert.match(r.stdout, /\(2\) FAIL[^\n]*FAIL at tick 200/);
  assert.match(r.stdout, /\(1\) PASS/);
}, (x) => { x.trace[203].entities[0].pos[0] += 1; return x; }));

test('mutation item 3: ours tank state changes after unpause FAILs (3) at tick 202', () => withFiles((o, u) => {
  const r = run(o, u);
  assert.equal(r.status, 1);
  assert.match(r.stdout, /\(3\) FAIL[^\n]*tick 202/);
}, (x) => { x.trace[207].entities[0].state = 7; return x; }));

test('original with no records while paused (gap over ours span) passes; resume is compared by tick', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'rul07-'));
  try {
    const rs = tickRecordSize(1), full = origBuf();   // drop the five paused records (indices 201..205): records go 200 -> 201
    writeFileSync(path.join(dir, 'ticks.bin'), Buffer.concat([full.subarray(0, 28 + 201 * rs), full.subarray(28 + 206 * rs)]));
    writeFileSync(path.join(dir, 'ours.json'), JSON.stringify(oursObj()));
    const r = run(path.join(dir, 'ticks.bin'), path.join(dir, 'ours.json'));
    assert.equal(r.status, 0, r.stdout + r.stderr);
    assert.match(r.stdout, /no records while paused/);
    for (const id of [1, 2, 3]) assert.match(r.stdout, new RegExp(`\\(${id}\\) PASS`));
  } finally { rmSync(dir, { recursive: true, force: true }); }
});

test('spanOf ignores a tick repeat before the pause tick and a trace that never reaches it', () => {
  assert.equal(spanOf([{ tick: 0 }, { tick: 1 }, { tick: 1 }, { tick: 2 }], 200), null);
  assert.equal(spanOf([{ tick: 0 }, { tick: 1 }, { tick: 2 }, { tick: 2 }, { tick: 200 }], 200), null);
  assert.deepEqual(spanOf([{ tick: 198 }, { tick: 199 }, { tick: 199 }, { tick: 199 }, { tick: 200 }], 200), { s: 2, e: 3 });   // real ours: holds P-1
});

test('--help exits 0 and a missing original is FAIL with exit 1', () => {
  const h = spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' });
  assert.equal(h.status, 0);
  assert.match(h.stdout, /--scenario/);
  withFiles((o, u) => {
    const r = spawnSync(process.execPath, [script, '--orig', path.join(path.dirname(o), 'nope.bin'), '--ours', u], { encoding: 'utf8' });
    assert.equal(r.status, 1);
    assert.match(r.stdout, /missing data/);
  });
});

test('orig active non-comparable slots (light, gun_barrel, tank_gun, ground_shadow, null) are ignored', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'rul07-'));
  try {
    const o = path.join(dir, 'ticks.bin'), u = path.join(dir, 'ours.json');
    writeFileSync(o, origBuf([0x00, 0x08, 0x15, 0x3d, 0xfa]));
    writeFileSync(u, JSON.stringify(oursObj()));
    const r = run(o, u);
    assert.equal(r.status, 0, r.stdout + r.stderr);
    for (const id of [1, 2, 3]) assert.match(r.stdout, new RegExp(`\\(${id}\\) PASS`));
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
