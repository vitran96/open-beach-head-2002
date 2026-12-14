// node --test tools/trace/   (VL-02)
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { diffTraces, divergingCall, worldPos, STATE_MAP, mapState, stateMatches, diffProperties } from './diff.mjs';
import { decodeSlot, parseTrace, tickCallers, findTick } from './decode.mjs';
import { TRACE_HEADER_SIZE, TICK_RECORD_SIZE, TICK_PREFIX_SIZE, ENTITY_COUNT, ENTITY_STRIDE, ENTITY_FIELDS, STATE_FIELDS, TRACE_MAGIC, TRACE_VERSION, TRACE_VERSIONS, RAND_CALLER_SLOTS, CALLER_BLOCK_SIZE, tickRecordSize, slotsOfKind } from './layout.mjs';
import { lcgSteps, randPerTick, traceRandSeries } from './metrics/rand.mjs';
import { callerSummary, firstStateDiff } from './metrics/callers.mjs';
import { stateHistogram } from './metrics/states.mjs';
import { SCENARIOS } from '../../scripts/trace/scenarios.mjs';
import { parseNames, nameOf } from './names.mjs';
import { levelHeader } from './ours.mjs';

const lcg = (x) => (Math.imul(x >>> 0, 214013) + 2531011) >>> 0;
const SLOT = slotsOfKind('tank')[0], TICKS = 3;
const off = (name) => ENTITY_FIELDS.find((f) => f.name === name).off;

// synthetic original trace: tank in SLOT active, rng advances one lcg step per tick
// version 1 = no rand-caller block; callers[t] = return addresses of tick t's rand calls (v2 only)
function makeBuf(version = TRACE_VERSION, callers = []) {
  const rs = tickRecordSize(version);
  const buf = Buffer.alloc(TRACE_HEADER_SIZE + TICKS * rs);
  buf.write(TRACE_MAGIC, 0, 'latin1'); buf.writeUInt32LE(version, 4);
  [ENTITY_STRIDE, ENTITY_COUNT, 124, 650, 1].forEach((v, i) => buf.writeUInt32LE(v, 8 + i * 4));
  let r = 12345;
  for (let t = 0; t < TICKS; t++) {
    const rec = TRACE_HEADER_SIZE + t * rs;
    buf.writeUInt32LE(t, rec); buf.writeUInt32LE(r, rec + 4);
    if (version >= 2) { const c = callers[t] ?? [], at = rec + TICK_RECORD_SIZE; buf.writeUInt32LE(c.length, at); c.slice(0, RAND_CALLER_SLOTS).forEach((a, i) => buf.writeUInt32LE(a, at + 4 + 4 * i)); }
    const e = rec + TICK_PREFIX_SIZE + SLOT * ENTITY_STRIDE;
    buf.writeInt32LE(1, e); buf.writeInt32LE(-1, e + off('parent')); buf.writeFloatLE(100 + t, e + off('pos_x')); buf.writeFloatLE(5, e + off('pos_y')); buf.writeFloatLE(-50, e + off('pos_z')); buf.writeFloatLE(90, e + off('yaw_deg'));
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
test('ignoreYaw skips the yaw only, positions are still compared', () => {
  const o = diffTraces(makeBuf(), oursOf((t) => { t[1].entities[0].yaw = 200; t[2].entities[0].pos[0] += 5; }), 'tank', { ignoreYaw: true });
  assert.equal(o.firstDiv.tick, 2); assert.match(o.firstDiv.reason, /pos/);
  assert.equal(diffTraces(makeBuf(), oursOf((t) => { t[1].entities[0].yaw = 200; }), 'tank', { ignoreYaw: true }).firstDiv, null);
  assert.match(diffTraces(makeBuf(), oursOf((t) => { t[1].entities[0].yaw = 200; }), 'tank').firstDiv.reason, /yaw/);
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
  assert.equal(tickRecordSize(1), 166408);   // literals, not the constants: v1 as the old probe wrote it, v2 = v1 + 4 * (1 + 128)
  assert.equal(tickRecordSize(2), 166924);
  for (const v of TRACE_VERSIONS) assert.equal(parseTrace(makeBuf(v)).tickCount, TICKS, `version ${v}`);
  const buf = makeBuf();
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

// ---- T1-b: rand callers, trace versions 1 and 2

const SRC = (f) => readFileSync(new URL(f, import.meta.url), 'utf8');

test('v1 and v2 fixtures both decode; the same game state gives the same diff', () => {
  const v1 = makeBuf(1), v2 = makeBuf(2);
  assert.equal(parseTrace(v1).version, 1); assert.equal(parseTrace(v2).version, 2);
  assert.equal(parseTrace(v2).recordSize, TICK_RECORD_SIZE + CALLER_BLOCK_SIZE);
  for (const b of [v1, v2]) {
    assert.equal(decodeSlot(b, 2, SLOT).entity.pos_x, 102);   // records after the first one: a wrong stride shows here
    assert.equal(findTick(b, 2), 2);
    assert.equal(diffTraces(b, oursOf(), 'tank').matchedTicks, TICKS);
  }
  assert.equal(tickCallers(v1, 0), null);   // v1 has no list
  assert.equal(firstStateDiff(v1, v2), -1);
  const moved = makeBuf(2); moved.writeFloatLE(7, TRACE_HEADER_SIZE + 2 * tickRecordSize(2) + TICK_PREFIX_SIZE + SLOT * ENTITY_STRIDE + off('pos_x'));
  assert.equal(firstStateDiff(v1, moved), 2);   // a state byte that differs is found
  assert.throws(() => parseTrace(makeBuf(2).subarray(0, makeBuf(2).length - 4)), /whole ticks/);
  const bad = makeBuf(2); bad.writeUInt32LE(3, 4);
  assert.throws(() => parseTrace(bad), /unsupported trace version 3/);
});

test('v2 keeps all N return addresses of a tick in call order; a longer list is counted, not stored', () => {
  const calls = [[], [0x4021c8, 0x40acfe, 0x40acfe], Array.from({ length: RAND_CALLER_SLOTS + 5 }, (_, i) => 0x401000 + i)];
  const b = makeBuf(2, calls);
  assert.deepEqual(tickCallers(b, 0), { count: 0, addrs: [] });
  assert.deepEqual(tickCallers(b, 1), { count: 3, addrs: [0x4021c8, 0x40acfe, 0x40acfe] });
  const t2 = tickCallers(b, 2);
  assert.equal(t2.count, RAND_CALLER_SLOTS + 5); assert.equal(t2.addrs.length, RAND_CALLER_SLOTS); assert.equal(t2.addrs[RAND_CALLER_SLOTS - 1], 0x401000 + RAND_CALLER_SLOTS - 1);
  const s = randPerTick([1, 2, 3], [null, { count: 2, addrs: [7, 8] }, undefined]);
  assert.deepEqual([s[1].caller, s[1].callers, s[1].callerCount, s[2].caller, s[0].callers], [7, [7, 8], 2, null, null]);
});

test('divergingCall names the first call whose step differs, else the first call', () => {
  const a = [0x4021c8, 0x40acfe, 0x40ad6c];   // orig made 3 calls
  assert.equal(divergingCall(3, 1, a).index, 1);                        // ours stopped after 1: orig call 2 is the first one ours lacks
  assert.match(divergingCall(3, 1, a).text, /orig caller jet_state_2\+0x5 \(call 2 of 3\)/);
  assert.equal(divergingCall(3, 0, a).index, 0);
  assert.equal(divergingCall(2, 4, a.slice(0, 2)).index, 1);            // ours made extra calls: orig's last call, said so
  assert.match(divergingCall(2, 4, a.slice(0, 2)).text, /ours made an extra call after it/);
  assert.equal(divergingCall(3, 3, a).index, 0);                        // equal counts: first call
  assert.equal(divergingCall(3, -1, a).index, 0);                       // unknown ours: first call
  assert.equal(divergingCall(0, 2, []), null); assert.equal(divergingCall(3, 1, null), null);
  assert.equal(divergingCall(RAND_CALLER_SLOTS + 4, 2, a).index, 2);   // more calls than stored, blamed index inside the stored list: fine
  assert.equal(divergingCall(5, 4, a), null);                           // blamed call 5 was not stored: no guess
});

test('the diff prints the orig caller on an rng divergence (v2), and nothing wrong on v1', () => {
  const extra = (t) => { t[2].rng = lcg(lcg(t[2].rng)); };   // ours: 2 calls on tick 2, orig 1 -> orig made fewer calls
  const d2 = diffTraces(makeBuf(2, [[], [], [0x40acfe]]), oursOf(extra), 'tank');
  assert.match(d2.firstDiv.reason, /orig caller jet_state_2\+0x5 \(call 1 of 1, ours made an extra call after it\)/);
  const nb = makeBuf(2, [[], [], []]); nb.writeUInt32LE(nb.readUInt32LE(TRACE_HEADER_SIZE + tickRecordSize(2) + 4), TRACE_HEADER_SIZE + 2 * tickRecordSize(2) + 4);   // orig tick 2: rng unchanged = no call
  const none = diffTraces(nb, oursOf(), 'tank');   // ours makes the one call
  assert.match(none.firstDiv.reason, /orig made no rand call on this tick/);
  const d1 = diffTraces(makeBuf(1), oursOf(extra), 'tank');
  assert.equal(d1.firstDiv.tick, 2); assert.doesNotMatch(d1.firstDiv.reason, /caller/);
  // orig made MORE calls than ours: the first call ours lacks
  const buf = makeBuf(2, [[], [], [0x4021c8, 0x40acfe]]);
  const fewer = diffTraces(buf, oursOf((t) => { t[2].rng = t[1].rng; }), 'tank');   // ours made 0 calls on tick 2
  assert.equal(fewer.firstDiv.tick, 2);
});

test('callerSummary counts callers and flags a hook count that disagrees with the rng steps', () => {
  const ok = callerSummary(makeBuf(2, [[], [0x40acfe], [0x40acfe]]));
  assert.equal(ok.calls, 2); assert.equal(ok.byCaller.get(0x40acfe), 2); assert.equal(ok.countMismatch, 0);
  assert.equal(callerSummary(makeBuf(2, [[], [], [0x40acfe]])).countMismatch, 1);   // tick 1 advanced the rng once but the hook saw nothing
  assert.throws(() => callerSummary(makeBuf(1)), /version 1/);
});

test('probe.c and layout.mjs agree on version, caller slots and the stub bound', () => {
  const c = SRC('../bh2-probe/probe.c');
  assert.equal(Number(/#define TRACE_VERSION (\d+)u/.exec(c)[1]), TRACE_VERSION);
  assert.equal(Number(/#define RAND_SLOTS (\d+)/.exec(c)[1]), RAND_CALLER_SLOTS);
  assert.match(c, new RegExp(`cmpl \\$${RAND_CALLER_SLOTS}, %ecx`));            // the asm stub's bound
  assert.doesNotMatch(c, /hdr\[7\] = \{[^}]*"BH2T"[^}]*\*\/, 1,/);            // the header takes the version from the constant, not a literal
});

// ---- T1-a: frame-aware paratrooper compare

const ROT = (deg) => { const r = deg * Math.PI / 180, c = Math.cos(r), s = Math.sin(r); return [1, 0, 0, 0, c, -s, 0, s, c]; };   // rotation about X
// squad fixture: carrier "shot" slot 0x126 at CARRIER with matrix M, soldier slot 0x166 parented to it at local (0,-300,0); ours holds the world position
const CARRIER = [-4704.1, 3992, -4748.2], M = ROT(40), LOCAL = [0, -300, 0];
const worldOf = (m = M) => CARRIER.map((b, r) => b + m[r * 3] * LOCAL[0] + m[r * 3 + 1] * LOCAL[1] + m[r * 3 + 2] * LOCAL[2]);
function squadBuf(extra = () => {}) {
  const buf = makeBuf(2);
  for (let t = 0; t < TICKS; t++) {
    const rec = TRACE_HEADER_SIZE + t * tickRecordSize(2) + TICK_PREFIX_SIZE;
    const set = (slot, o) => { const e = rec + slot * ENTITY_STRIDE; for (const [k, v] of Object.entries(o)) { if (k === 'active' || k === 'parent') buf.writeInt32LE(v, e + off(k)); else buf.writeFloatLE(v, e + off(k)); } };
    set(SLOT, { active: 0 });
    set(0x126, { active: 1, parent: -1, pos_x: CARRIER[0], pos_y: CARRIER[1], pos_z: CARRIER[2], pitch_deg: 40, m00: M[0], m01: M[1], m02: M[2], m10: M[3], m11: M[4], m12: M[5], m20: M[6], m21: M[7], m22: M[8] });
    set(0x166, { active: 1, parent: 0x126, pos_x: LOCAL[0], pos_y: LOCAL[1], pos_z: LOCAL[2], yaw_deg: 337.5 });
    extra(set, t);
  }
  return buf;
}
const squadOurs = (pos, mut = () => {}) => {
  let r = 12345; const trace = [];
  for (let t = 0; t < TICKS; t++) { trace.push({ tick: t, rng: r, entities: [{ kind: 'soldier', pos: [...pos], yaw: -135 }] }); r = lcg(r); }
  mut(trace);
  return { trace, rand: randPerTick(trace.map((x) => x.rng)) };
};

test('worldPos: carrier position plus the carrier matrix times the local offset', () => {
  const w = worldPos(squadBuf(), 1, decodeSlot(squadBuf(), 1, 0x166));
  assert.equal(w.parent, 0x126);
  worldOf().forEach((v, i) => assert.ok(Math.abs(w.pos[i] - v) < 0.1, `axis ${i}: ${w.pos[i]} vs ${v}`));
  assert.ok(Math.abs(w.pos[1] - (CARRIER[1] - 300)) > 20, 'the rotated carrier must move Y away from the unrotated offset');   // a matrix-less port of this function fails here
  // an unparented slot is its own position; a carrier that is itself parented is reported, not guessed
  assert.deepEqual(worldPos(squadBuf(), 0, decodeSlot(squadBuf(), 0, 0x126)).pos.map(Math.round), CARRIER.map(Math.round));
  const nested = squadBuf((set) => set(0x126, { parent: 0x127 }));
  assert.equal(worldPos(nested, 0, decodeSlot(nested, 0, 0x166)), null);
  assert.match(diffTraces(nested, squadOurs(worldOf()), 'soldier').firstDiv.reason, /unresolved frame/);
});

test('hanging trooper: ours at the carrier-frame world position matches; the local offset alone or the carrier origin does not', () => {
  assert.equal(diffTraces(squadBuf(), squadOurs(worldOf()), 'soldier').firstDiv, null);
  const bad = diffTraces(squadBuf(), squadOurs([CARRIER[0], CARRIER[1] - 300, CARRIER[2]]), 'soldier');   // ignores the carrier's rotation
  assert.equal(bad.firstDiv.tick, 0); assert.match(bad.firstDiv.reason, /carrier slot 0x126 frame/);
  assert.equal(diffTraces(squadBuf(), squadOurs(LOCAL), 'soldier').firstDiv.tick, 0);   // the old compare: the raw local offset
});

test('firstDivLanded skips parented troopers but not a landed one', () => {
  // soldier 0 hangs on every tick, ours is wrong: firstDiv at 0, no landed divergence
  const hang = diffTraces(squadBuf(), squadOurs([0, 0, 0]), 'soldier');
  assert.equal(hang.firstDiv.tick, 0); assert.equal(hang.firstDivLanded, null); assert.equal(hang.matchedLanded, TICKS);
  // from tick 1 the trooper has landed (parent -1, world position); a wrong ours is a landed divergence at tick 1
  const landed = squadBuf((set, t) => { if (t >= 1) set(0x166, { parent: -1, pos_x: 10, pos_y: 20, pos_z: 30 }); });
  const o = squadOurs(worldOf(), (tr) => { for (let t = 1; t < TICKS; t++) tr[t].entities[0].pos = [10, 20, 99]; });
  const d = diffTraces(landed, o, 'soldier');
  assert.equal(d.firstDiv.tick, 1); assert.equal(d.firstDivLanded.tick, 1); assert.match(d.firstDivLanded.reason, /soldier#0 pos: orig \(10\.0,20\.0,30\.0\)/);
  // several soldiers: the second one is compared too
  const two = squadBuf((set) => set(0x167, { active: 1, parent: -1, pos_x: 5, pos_y: 5, pos_z: 5, yaw_deg: 0 }));
  const o2 = squadOurs(worldOf(), (tr) => { for (const x of tr) x.entities.push({ kind: 'soldier', pos: [5, 5, 50], yaw: 0 }); });
  assert.match(diffTraces(two, o2, 'soldier').firstDiv.reason, /soldier#1 pos/);
});

// ---- T1-c: scenarios and histograms

test('long scenarios carry Aggression, the 300-tick baseline scenarios do not (L23, L34); levels are unique', () => {
  const base = ['apc1', 'tank', 'squad', 'c130', 'jet'], long = ['apc1-long', 'apc2', 'apcbox', 'tank-long', 'jet-long', 'ch53', 'cobra', 'squad-long'];
  for (const n of base) { assert.doesNotMatch(SCENARIOS[n].text, /Aggression/, n); assert.equal(SCENARIOS[n].ticks, 300); assert.ok(SCENARIOS[n].levelNo >= 95); }
  for (const n of long) { assert.match(SCENARIOS[n].text, /\r\nAggression 1 3 3 3\r\n/, n); assert.ok(SCENARIOS[n].levelNo >= 85 && SCENARIOS[n].levelNo <= 94, n); }
  const textOf = new Map();   // a level number may repeat only for byte-identical text (scripts/trace/scenarios.mjs allocation)
  for (const v of Object.values(SCENARIOS)) { assert.equal(textOf.get(v.levelNo) ?? v.text, v.text, `${v.name} shares Level_${v.levelNo} with other text`); textOf.set(v.levelNo, v.text); }
  for (const [k, v] of Object.entries(SCENARIOS)) {
    assert.equal(v.name, k); assert.match(v.text, /\r\nDelay [1-9]\d*\r\nEnd\r\n$/); assert.doesNotMatch(v.text, /Delay 0/);
    for (const ev of v.input?.events ?? []) if (typeof ev.key === 'string') assert.equal(ev.key, ev.key.toLowerCase(), `${k} key must be lowercase for BH2.exe 0x40216b`);
  }
  assert.match(SRC('./report.mjs').split('\n').slice(0, 6).join('\n'), /85\.\.92|85\.\.99/);   // the header comment names the real levels it overwrites
});

test('stateHistogram counts slot-ticks per original state and the first tick', () => {
  const buf = makeBuf(2);
  const stSet = (t, v) => buf.writeInt32LE(v, TRACE_HEADER_SIZE + t * tickRecordSize(2) + TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + SLOT * 124 + STATE_FIELDS.find((f) => f.name === 'state').off);
  stSet(0, 3); stSet(1, 3); stSet(2, 9);
  const h = stateHistogram(buf, 'tank');
  assert.deepEqual(h.states, { 3: { ticks: 2, first: 0 }, 9: { ticks: 1, first: 2 } });
  assert.equal(h.activeTicks, TICKS); assert.equal(h.maxAbsX, 102); assert.equal(h.maxAbsZ, 50);
});

// ---- T1-d: state map and property mode

test('state map covers spec/re/state-map.md kinds, C130 i[0], and rejects unmapped states', () => {
  assert.deepEqual(Object.keys(STATE_MAP), ['tank', 'apc1', 'apc2', 'apc3', 'jet', 'cobra', 'ch53', 'c130', 'soldier']);
  assert.equal(stateMatches('tank', 0, 98), true);      // GU_WRECK -> orig 0
  assert.equal(stateMatches('tank', 3, 97), false);     // port-only / unmapped
  assert.equal(mapState('tank', 7).name, 'T_BRAKE');
  assert.equal(stateMatches('apc1', 0, 0), true);       // APC_PARKED -> orig 0
  assert.equal(stateMatches('apc3', 18, 18), true);     // A_VOLLEY -> orig 0x12
  assert.equal(stateMatches('jet', 15, 99), true);
  assert.equal(stateMatches('jet', 16, 99), true);
  assert.equal(stateMatches('jet', 10, 10), false);     // unreachable 0xA not modelled
  assert.equal(stateMatches('cobra', 14, 99), true);
  assert.equal(stateMatches('ch53', 0, 0), true);       // A2: orig 0 final leave tick
  assert.equal(stateMatches('ch53', 7, 7), true);
  assert.equal(stateMatches('ch53', 14, 99), true);
  assert.equal(stateMatches('c130', 0, { state: 0 }), true);              // A2: orig 0 final leave tick
  assert.equal(stateMatches('c130', 0, { state: 2, i: [2] }), false);
  assert.equal(stateMatches('c130', 3, { state: 2 }), true);              // coarse without i[0]
  assert.equal(stateMatches('c130', 3, { state: 2, i: [1] }), true);      // i[0] = 1 -> orig 3
  assert.equal(stateMatches('c130', 3, { state: 2, i: [0] }), false);     // i[0] = 0 -> orig 2 only
  assert.equal(stateMatches('soldier', 0, 0), true);                       // SO_DEAD -> orig 0
  assert.equal(stateMatches('soldier', 9, 9), true);                      // SO_EXIT -> orig 5/9
  assert.equal(stateMatches('soldier', 5, 9), true);
  assert.equal(stateMatches('soldier', 0x26, 4), true);                   // SO_RIFLE settled
  assert.equal(stateMatches('soldier', 0x46, 7), false);                  // SO_DYING < 0x46
  assert.equal(stateMatches('soldier', 0x46, 8), true);                   // SO_BLAST covers 0x46..0x4A
  assert.equal(stateMatches('bomber', 2, 2), true);                       // unmapped kind ignored
});

test('diffTraces prints "state ours NAME (orig N)" when mapped states differ', () => {
  const buf = makeBuf(2);
  const stOff = STATE_FIELDS.find((f) => f.name === 'state').off;
  const setSt = (t, v) => buf.writeInt32LE(v, TRACE_HEADER_SIZE + t * tickRecordSize(2) + TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + SLOT * 124 + stOff);
  setSt(0, 1); setSt(1, 3); setSt(2, 0);
  const ok = diffTraces(buf, oursOf((tr) => { tr[0].entities[0].state = 1; tr[1].entities[0].state = 3; tr[2].entities[0].state = 98; }), 'tank');
  assert.equal(ok.firstDiv, null);
  const bad = diffTraces(buf, oursOf((tr) => { tr[0].entities[0].state = 1; tr[1].entities[0].state = 7; tr[2].entities[0].state = 98; }), 'tank');
  assert.equal(bad.firstDiv.tick, 1);
  assert.equal(bad.firstDiv.reason, 'tank#0 state ours T_BRAKE (orig 3)');
});

function propBuf(ticks, entries, spotlight = false) {
  const rs = tickRecordSize(2);
  const buf = Buffer.alloc(TRACE_HEADER_SIZE + ticks * rs);
  buf.write(TRACE_MAGIC, 0, 'latin1'); buf.writeUInt32LE(2, 4);
  [ENTITY_STRIDE, ENTITY_COUNT, 124, 650, 1].forEach((v, i) => buf.writeUInt32LE(v, 8 + i * 4));
  const stOff = STATE_FIELDS.find((f) => f.name === 'state').off;
  for (let t = 0; t < ticks; t++) {
    const rec = TRACE_HEADER_SIZE + t * rs;
    buf.writeUInt32LE(t, rec); buf.writeUInt32LE(1, rec + 4);
    for (let s = 0; s < ENTITY_COUNT; s++) buf.writeInt32LE(-1, rec + TICK_PREFIX_SIZE + s * ENTITY_STRIDE + off('parent'));   // L41: explicit -1
    if (spotlight) buf.writeInt32LE(1, rec + TICK_PREFIX_SIZE + 1 * ENTITY_STRIDE);
    for (const [slot, st] of entries[t] ?? []) {
      buf.writeInt32LE(1, rec + TICK_PREFIX_SIZE + slot * ENTITY_STRIDE);
      buf.writeInt32LE(st, rec + TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + slot * 124 + stOff);
    }
  }
  return buf;
}

test('diffProperties compares flags, counts, spawn ticks, and mapped state sequences', () => {
  const tankSlot = slotsOfKind('tank')[0], jetSlot = slotsOfKind('jet')[0], c130Slot = slotsOfKind('c130')[0];
  const orig = propBuf(5, [
    [[tankSlot, 1], [jetSlot, 1]],
    [[tankSlot, 3], [jetSlot, 2], [c130Slot, 1]],
    [[tankSlot, 3], [jetSlot, 15], [c130Slot, 2]],
    [[tankSlot, 6], [jetSlot, 16], [c130Slot, 3]],
    [[tankSlot, 3], [c130Slot, 4]],
  ], true);
  assert.equal(diffProperties(orig, orig).ok, true);   // self-diff = 0 differences

  const mkOurs = (mut = () => {}) => {
    const trace = [
      { tick: 0, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 1, parent: -1, pos: [0, 0, 0], yaw: 0 }, { slot: jetSlot, kind: 'jet', active: true, state: 1, parent: -1, pos: [0, 0, 0], yaw: 0 }] },
      { tick: 1, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 3, parent: -1, pos: [0, 0, 0], yaw: 0 }, { slot: jetSlot, kind: 'jet', active: true, state: 2, parent: -1, pos: [0, 0, 0], yaw: 0 }, { slot: c130Slot, kind: 'c130', active: true, state: 1, parent: -1, pos: [0, 0, 0], yaw: 0 }] },
      { tick: 2, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 6, parent: -1, pos: [0, 0, 0], yaw: 0 }, { slot: jetSlot, kind: 'jet', active: true, state: 99, parent: -1, pos: [0, 0, 0], yaw: 0 }, { slot: c130Slot, kind: 'c130', active: true, state: 2, parent: -1, pos: [0, 0, 0], yaw: 0 }] },
      { tick: 3, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 6, parent: -1, pos: [0, 0, 0], yaw: 0 }, { slot: jetSlot, kind: 'jet', active: true, state: 99, parent: -1, pos: [0, 0, 0], yaw: 0 }, { slot: c130Slot, kind: 'c130', active: true, state: 2, parent: -1, pos: [0, 0, 0], yaw: 0 }] },
      { tick: 4, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 3, parent: -1, pos: [0, 0, 0], yaw: 0 }, { slot: c130Slot, kind: 'c130', active: true, state: 2, parent: -1, pos: [0, 0, 0], yaw: 0 }] },
    ];
    const header = { t1: { spotlight: true } };
    mut(trace, header);
    return { header, trace };
  };
  assert.equal(diffProperties(orig, mkOurs()).ok, true);   // coarse jet 99 -> [15,16], c130 2 -> [2,3,4], shifted tank 6 timing

  // flag mismatch
  const badFlag = diffProperties(orig, mkOurs((_, h) => { h.t1.spotlight = false; }));
  assert.equal(badFlag.ok, false); assert.match(badFlag.diffs[0], /spotlight/);

  // count mismatch
  const badCnt = diffProperties(orig, mkOurs((tr) => { tr[4].entities.push({ slot: tankSlot + 1, kind: 'tank', active: true, state: 1, parent: -1 }); }));
  assert.equal(badCnt.ok, false); assert.match(badCnt.diffs[0], /tank count: orig 1, ours 2/);

  // spawn tick mismatch
  const badSpawn = diffProperties(orig, mkOurs((tr) => { tr[0].entities = tr[0].entities.filter((e) => e.kind !== 'tank'); }));
  assert.equal(badSpawn.ok, false); assert.match(badSpawn.diffs[0], /tank#0 spawn tick: orig 0, ours 1/);

  // state sequence mismatch prints "state ours NAME (orig N)"
  const badSeq = diffProperties(orig, mkOurs((tr) => { tr[2].entities[0].state = 7; tr[3].entities[0].state = 7; }));
  assert.equal(badSeq.ok, false); assert.match(badSeq.diffs[0], /tank#0 state ours T_BRAKE \(orig 6\)/);

  // c130 with explicit i[0]: [0,1,2] matches [2,3,4], skipping 1 fails on orig 3
  const okC130 = diffProperties(orig, mkOurs((tr) => {
    tr[2].entities.find((e) => e.kind === 'c130').i = [0];
    tr[3].entities.find((e) => e.kind === 'c130').i = [1];
    tr[4].entities.find((e) => e.kind === 'c130').i = [2];
  }));
  assert.equal(okC130.ok, true);
  const badC130 = diffProperties(orig, mkOurs((tr) => {
    tr[2].entities.find((e) => e.kind === 'c130').i = [0];
    tr[3].entities.find((e) => e.kind === 'c130').i = [0];
    tr[4].entities.find((e) => e.kind === 'c130').i = [2];
  }));
  assert.equal(badC130.ok, false); assert.match(badC130.diffs[0], /c130#0 state ours 2\(i0=2\) \(orig 3\)/);

  // CLI property mode exits 0 on match and 1 on mismatch
  const dir = mkdtempSync(path.join(tmpdir(), 'prop-'));
  try {
    const binPath = path.join(dir, 'orig.bin'), okPath = path.join(dir, 'ok.json'), badPath = path.join(dir, 'bad.json');
    writeFileSync(binPath, orig);
    writeFileSync(okPath, JSON.stringify(mkOurs()));
    writeFileSync(badPath, JSON.stringify(mkOurs((tr) => { tr[2].entities[0].state = 7; })));
    const out = execFileSync(process.execPath, [fileURLToPath(new URL('./diff.mjs', import.meta.url)), 'property', binPath, okPath], { encoding: 'utf8' });
    assert.match(out, /tank: count 1\/1, spawns \[0\] vs \[0\], match/);
    assert.throws(() => execFileSync(process.execPath, [fileURLToPath(new URL('./diff.mjs', import.meta.url)), 'property', binPath, badPath], { encoding: 'utf8' }), (err) => err.status === 1 && /state ours T_BRAKE \(orig 6\)/.test(err.stdout));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test('tank-shot: a seed without a SHOT_AIM table throws instead of reusing seed 1', async () => {
  const { shotInput, inputFor, SCENARIOS } = await import('../../scripts/trace/scenarios.mjs');
  assert.throws(() => shotInput(99), /no SHOT_AIM table for seed 99/);
  assert.throws(() => inputFor(SCENARIOS['tank-shot'], 99), /no SHOT_AIM/);
  assert.ok(inputFor(SCENARIOS['tank-shot'], 1).events.length > 70);
});

test('report: noDefault scenarios run only when named; a shared level number is backed up once', async () => {
  const { selectScenarios, writeLevelTexts } = await import('./select.mjs');
  const scen = { a: { levelNo: 5, text: 'A' }, b: { levelNo: 6, text: 'B', noDefault: true }, c: { levelNo: 5, text: 'A' } };
  assert.deepEqual(selectScenarios(scen, undefined), ['a', 'c']);
  assert.deepEqual(selectScenarios(scen, 'b,a'), ['b', 'a']);
  assert.match(SRC('./report.mjs'), /selectScenarios\(SCENARIOS, process\.env\.SCENARIO\)/);
  const files = new Map([['/d/Level_5', 'SHIPPED']]);   // a.text is written first, then c (same number) must not overwrite the backup
  const io = { existsSync: (p) => files.has(p), readFileSync: (p) => files.get(p), writeFileSync: (p, t) => files.set(p, t) };
  const backups = new Map();
  writeLevelTexts(['a', 'c'], scen, '/d', backups, io);
  assert.equal(files.get('/d/Level_5'), 'A');
  for (const [p, buf] of backups) files.set(p, buf);   // restore()
  assert.equal(files.get('/d/Level_5'), 'SHIPPED');
});
