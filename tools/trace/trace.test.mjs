// node --test tools/trace/   (VL-02)
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, mkdtempSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { diffTraces } from './diff.mjs';
import { decodeSlot, parseTrace } from './decode.mjs';
import { TRACE_HEADER_SIZE, TICK_RECORD_SIZE, TICK_PREFIX_SIZE, ENTITY_COUNT, ENTITY_STRIDE, ENTITY_FIELDS, TRACE_MAGIC, TRACE_VERSION, slotsOfKind } from './layout.mjs';
import { lcgSteps, randPerTick } from './metrics/rand.mjs';
import { parseNames, nameOf } from './names.mjs';
import { levelHeader } from './ours.mjs';

const lcg = (x) => (Math.imul(x >>> 0, 214013) + 2531011) >>> 0;
const SLOT = slotsOfKind('tank')[0], TICKS = 3;
const off = (name) => ENTITY_FIELDS.find((f) => f.name === name).off;

// synthetic original trace: tank in SLOT active, rng advances one lcg step per tick
function makeBuf() {
  const buf = Buffer.alloc(TRACE_HEADER_SIZE + TICKS * TICK_RECORD_SIZE);
  buf.write(TRACE_MAGIC, 0, 'latin1'); buf.writeUInt32LE(TRACE_VERSION, 4);
  [ENTITY_STRIDE, ENTITY_COUNT, 124, 650, 1].forEach((v, i) => buf.writeUInt32LE(v, 8 + i * 4));
  let r = 12345;
  for (let t = 0; t < TICKS; t++) {
    const rec = TRACE_HEADER_SIZE + t * TICK_RECORD_SIZE;
    buf.writeUInt32LE(t, rec); buf.writeUInt32LE(r, rec + 4);
    const e = rec + TICK_PREFIX_SIZE + SLOT * ENTITY_STRIDE;
    buf.writeInt32LE(1, e); buf.writeFloatLE(100 + t, e + off('pos_x')); buf.writeFloatLE(5, e + off('pos_y')); buf.writeFloatLE(-50, e + off('pos_z')); buf.writeFloatLE(90, e + off('yaw_deg'));
    r = lcg(r);
  }
  return buf;
}
const oursOf = (mut = () => {}) => {
  let r = 12345; const trace = [];
  for (let t = 0; t < TICKS; t++) { trace.push({ tick: t, rng: r, entities: [{ kind: 'tank', pos: [100 + t, 5, -50], yaw: 90 }] }); r = lcg(r); }
  mut(trace);
  return { trace, rand: randPerTick(trace.map((x) => x.rng)) };
};

test('identical traces match all ticks', () => {
  const d = diffTraces(makeBuf(), oursOf(), 'tank');
  assert.equal(d.firstDiv, null); assert.equal(d.matchedTicks, TICKS);
});
test('shifted position FAILS (VL-01)', () => {
  const d = diffTraces(makeBuf(), oursOf((t) => { t[1].entities[0].pos[0] += 5; }), 'tank');
  assert.equal(d.firstDiv?.tick, 1); assert.match(d.firstDiv.reason, /pos/);
});
test('shifted yaw FAILS, wraps at 360', () => {
  assert.match(diffTraces(makeBuf(), oursOf((t) => { t[2].entities[0].yaw = 95; }), 'tank').firstDiv.reason, /yaw/);
  assert.equal(diffTraces(makeBuf(), oursOf((t) => { t[2].entities[0].yaw = 90 + 360; }), 'tank').firstDiv, null);
});
test('NaN / missing values never pass silently', () => {
  assert.match(diffTraces(makeBuf(), oursOf((t) => { t[1].entities[0].pos[1] = NaN; }), 'tank').firstDiv.reason, /non-finite/);
  assert.match(diffTraces(makeBuf(), oursOf((t) => { delete t[1].entities[0].pos; }), 'tank').firstDiv.reason, /non-finite/);
  assert.match(diffTraces(makeBuf(), oursOf((t) => { t[1].entities[0].yaw = undefined; }), 'tank').firstDiv.reason, /non-finite/);
});
test('rand count and rng value differences are reported', () => {
  const extra = diffTraces(makeBuf(), oursOf((t) => { t[2].rng = lcg(lcg(t[2].rng)); }), 'tank');   // 2 steps instead of 1
  assert.equal(extra.firstDiv.tick, 2); assert.match(extra.firstDiv.reason, /rng state/);
  // same step count, shifted stream: only the value comparison catches it
  const shifted = diffTraces(makeBuf(), oursOf((t) => { for (let i = 1; i < TICKS; i++) t[i].rng = lcg(t[i].rng); }), 'tank');
  assert.equal(shifted.firstDiv.tick, 1);
});
test('unknown step count (-1 vs -1) is not a match', () => {
  const d = diffTraces(makeBuf(), oursOf((t) => { t[1].rng = 0xdeadbeef; t[2].rng = 7; }), 'tank');
  assert.equal(d.firstDiv.tick, 1); assert.match(d.firstDiv.reason, /unknown/);
  assert.equal(lcgSteps(1, 0xdeadbeef, 10), -1);
});
test('active count mismatch is reported', () => {
  assert.match(diffTraces(makeBuf(), oursOf((t) => { t[1].entities = []; }), 'tank').firstDiv.reason, /active count/);
});

test('layout decode uses named fields and the record size constants', () => {
  assert.equal(TICK_RECORD_SIZE, TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + 650 * 124);
  const buf = makeBuf();
  assert.equal(parseTrace(buf).tickCount, TICKS);
  const d = decodeSlot(buf, 2, SLOT);
  assert.equal(d.entity.pos_x, 102); assert.equal(d.entity.yaw_deg, 90); assert.equal(d.entity.x, undefined);
});

test('names.mjs maps an address to name+offset', () => {
  const names = parseNames('0x401000\tfoo\tconfirmed\n0x402000\tbar\tlikely\n');
  assert.equal(nameOf(0x401010, names), 'foo+0x10'); assert.equal(nameOf(0x402000, names), 'bar+0x0'); assert.equal(nameOf(0x400000, names), null);
  assert.match(nameOf(0x4021c8) ?? '', /^meters_and_end_conditions\+0x4$/);
});

test('levelHeader hashes the level text', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'lvh-')); writeFileSync(path.join(dir, 'Level_95'), 'abc');
  assert.equal(levelHeader(dir, 95).sha256, 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');
});

test('report/ours/diff never write into out/wine/game', () => {
  for (const f of ['report.mjs', 'ours.mjs', 'diff.mjs']) {
    const src = readFileSync(new URL(f, import.meta.url), 'utf8');
    // wineDir may only be listed and used as a symlink target; every write goes through copyDir/scenDir/outDir
    for (const m of src.matchAll(/^.*wineDir.*$/gm)) assert.match(m[0], /const wineDir|readdirSync\(wineDir\)|path\.join\(wineDir, f\)/, `${f}: ${m[0]}`);
    for (const m of src.matchAll(/(?:writeFileSync|rmSync|unlinkSync|mkdirSync|cpSync)\(([^,)]*)/g)) assert.doesNotMatch(m[1], /wine/i, `${f}: ${m[0]}`);
  }
});
