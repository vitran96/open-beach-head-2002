// node --test tools/trace/p9/ai23.test.mjs   (AI-23 shot-down fall compare on synthetic pairs; item 1 always FAILs on the fall step, see test a)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { compareShot } from './ai23.mjs';
import { ENTITY_COUNT, ENTITY_STRIDE, STATE_STRIDE, tickRecordSize } from '../layout.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'ai23.mjs');
const SLOT = 0xb2;   // first ch53 slot (layout.mjs ch53 range)
const RS = tickRecordSize(2);

// ticks[t] = { active, state, pos } of the shot unit at tick t; rows with active false are inactive. v2 trace layout.
function origBuf(ticks) {
  const buf = Buffer.alloc(28 + RS * ticks.length);
  buf.write('BH2T', 0, 'latin1');
  [[4, 2], [8, ENTITY_STRIDE], [12, ENTITY_COUNT], [16, STATE_STRIDE], [20, ENTITY_COUNT]].forEach(([o, v]) => buf.writeUInt32LE(v, o));
  ticks.forEach((u, t) => {
    const r = 28 + t * RS, eb = r + 8 + SLOT * ENTITY_STRIDE, sb = r + 8 + ENTITY_COUNT * ENTITY_STRIDE + SLOT * STATE_STRIDE;
    buf.writeUInt32LE(t, r);
    buf.writeInt32LE(u.active ? 1 : 0, eb);
    buf.writeInt32LE(-1, eb + 0x0c);   // parent: none
    u.pos.forEach((c, k) => buf.writeFloatLE(c, eb + 0x5c + 4 * k));
    buf.writeInt32LE(u.state, sb);
  });
  return buf;
}

// ours: same unit per tick; absent row = inactive (write_ents skips inactive entities)
function oursOf(ticks) {
  return { trace: ticks.map((u, t) => ({ tick: t, entities: u.active ? [{ slot: SLOT, kind: "ch53", active: true, state: u.state, pos: [...u.pos], ...(u.crash_init !== undefined ? { crash_init: u.crash_init } : {}) }] : [] })) };
}

// flight 2,2 then kill (orig 13) at t2, fall (orig 14) from t3, inactive at t6
const ORIG = [
  { active: 1, state: 2, pos: [100, 500, 0] },
  { active: 1, state: 2, pos: [110, 500, 0] },
  { active: 1, state: 13, pos: [120, 480, 0] },
  { active: 1, state: 14, pos: [120, 470, 0] },
  { active: 1, state: 14, pos: [120, 455, 0] },
  { active: 1, state: 14, pos: [120, 440, 0] },
  { active: 0, state: 14, pos: [120, 430, 0] },
];
// ours: state 2 then state 99 with crash_init (1 = dead start, 0 = dead fall)
const OURS = ORIG.map((u, t) => ({ ...u, state: t < 2 ? 2 : 99, ...(t >= 2 ? { crash_init: u.state === 13 ? 1 : 0 } : {}) }));
const failing = (items) => items.filter((it) => !it.pass).map((it) => it.id);

test('a: unmodified synthetic pair: items 1, 2, and 3 PASS with crash_init split', () => {
  const items = compareShot(origBuf(ORIG), oursOf(OURS), 'ch53');
  assert.deepEqual(items.map((it) => it.id), [1, 2, 3]);
  assert.equal(items[0].pass, true, items[0].text);
  assert.equal(items[1].pass, true, items[1].text);
  assert.equal(items[2].pass, true, items[2].text);
});

test('mutation: wrong fall tick in crash_init FAILs item 1', () => {
  const o = oursOf(OURS);
  o.trace[3].entities[0].crash_init = 1;
  const items = compareShot(origBuf(ORIG), o, 'ch53');
  assert.equal(items[0].pass, false);
  assert.match(items[0].text, /dead fall/);
});

test('mutation: ours fall tail position off by 1.5 at tick 4 FAILs item 2 and names the tick', () => {
  const o = oursOf(OURS);
  o.trace[4].entities[0].pos[1] += 1.5;
  const items = compareShot(origBuf(ORIG), o, 'ch53');
  assert.equal(items[1].pass, false);
  assert.match(items[1].text, /tick 4 pos/);
});

test('mutation: ours unit still present at the orig inactive tick FAILs item 2 (inactive tick)', () => {
  const late = ORIG.map((u, t) => (t === 6 ? { ...u, active: 1 } : u));
  const items = compareShot(origBuf(ORIG), oursOf(late.map((u, t) => ({ ...u, state: t < 2 ? 2 : 99 }))), 'ch53');
  assert.equal(items[1].pass, false);
  assert.match(items[1].text, /inactive tick orig 6, ours -1/);
});

test('mutation: ours kill record one tick late FAILs item 3 and names the kill tick', () => {
  const late = OURS.map((u, t) => ({ ...u, state: t < 3 ? 2 : 99 }));
  const items = compareShot(origBuf(ORIG), oursOf(late), 'ch53');
  assert.equal(items[2].pass, false);
  assert.match(items[2].text, /orig kill t=2 .*ours kill record \(state 99\) t=3/);
});

test('missing original data: every item FAILs (no shot unit found)', () => {
  const items = compareShot(origBuf(ORIG.map((u) => ({ ...u, state: 2 }))), oursOf(OURS), 'ch53');
  assert.deepEqual(failing(items), [1, 2, 3]);
});

test('--help exits 0; missing --scenario exits 2; missing data exits 1', () => {
  assert.equal(spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' }).status, 0);
  assert.equal(spawnSync(process.execPath, [script], { encoding: 'utf8' }).status, 2);
  const dir = mkdtempSync(path.join(tmpdir(), 'ai23-'));
  try {
    const r = spawnSync(process.execPath, [script, '--scenario', 'ch53-down', '--orig', path.join(dir, 'none.bin'), '--ours', path.join(dir, 'none.json')], { encoding: 'utf8' });
    assert.equal(r.status, 1);
    assert.match(r.stdout, /AI-23 item 3 FAIL: missing data/);
    writeFileSync(path.join(dir, 'ours.json'), JSON.stringify(oursOf(OURS)));
    writeFileSync(path.join(dir, 'ticks.bin'), origBuf(ORIG));
    const s = spawnSync(process.execPath, [script, '--scenario', 'ch53-down', '--orig', path.join(dir, 'ticks.bin'), '--ours', path.join(dir, 'ours.json')], { encoding: 'utf8' });
    assert.equal(s.status, 0);   // items 1, 2, 3 PASS with crash_init split
    assert.match(s.stdout, /AI-23 item 2 PASS/);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
