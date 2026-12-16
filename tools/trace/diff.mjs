#!/usr/bin/env node
// Compare BH2.exe trace (ticks.bin) vs ours (ours.mjs) for FT-30/31/32 and T1-d (lockstep & property modes).
// CLI: node tools/trace/diff.mjs property <orig.bin> <ours.json|ours.bin> [--kinds k1,k2]
//      node tools/trace/diff.mjs lockstep <orig.bin> <ours.json> <kind> [--ignore-yaw]
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { parseTrace, decodeSlot, tickCallers } from './decode.mjs';
import { slotsOfKind, TRACE_HEADER_SIZE, TICK_PREFIX_SIZE, ENTITY_COUNT, ENTITY_STRIDE, STATE_STRIDE, ENTITY_FIELDS, STATE_FIELDS } from './layout.mjs';
import { randPerTick } from './metrics/rand.mjs';
import { nameOf } from './names.mjs';

const POS_TOL = 1.0, SOLDIER_POS_TOL = 8.0, YAW_TOL = 0.5, SPAWN_YAW_TOL = 1.0;   // SPEC-DEBUG-105: spawn position within 1 unit per axis, heading within 1 degree
const fin = (...v) => v.every(Number.isFinite);
const angDiff = (a, b) => { const d = Math.abs(a - b) % 360; return Math.min(d, 360 - d); };
const f1 = (v) => (Number.isFinite(v) ? v.toFixed(1) : String(v));
const range = (lo, hi) => Array.from({ length: hi - lo + 1 }, (_, i) => lo + i);

const ACTIVE_OFF = ENTITY_FIELDS.find((f) => f.name === 'active').off;
const PARENT_OFF = ENTITY_FIELDS.find((f) => f.name === 'parent').off;
const STATE_OFF = STATE_FIELDS.find((f) => f.name === 'state').off;

// Ours state number -> { name, orig: [orig N...] } per kind (spec/re/state-map.md; L30).
// Note: ch53 and cobra 3/4 reflect src/game/ai.c after S1-b (SPEC-GAME-095/096: state numbers aligned to orig 1..12 / 3..4; state-map.md sec 5 predates S1-b).
const GROUND_COMMON = { 1: ['GU_SPAWN', [1]], 2: ['G_START', [2]], 3: ['G_DRIVE', [3]], 4: ['G_TURN', [4]], 5: ['G_HOME', [5]], 6: ['G_WANDER', [6]] };
const APC_STATES = {
  0: ['APC_PARKED', [0]], ...GROUND_COMMON,
  7: ['A_HALT', [7]], 8: ['A_HALTWAIT', [8]], 9: ['A_RAMP', [9]], 10: ['A_WAIT', [10]], 11: ['A_CLOSE', [11]],
  12: ['A_BRAKE', [12]], 13: ['A_TURRET', [13]], 14: ['A_GUN', [14]], 15: ['A_FIRE2', [15]],
  16: ['A_RESUME', [16]], 17: ['A_AVOID', [17]], 18: ['A_VOLLEY', [18]],
};
export const STATE_MAP = {
  tank: { ...GROUND_COMMON, 7: ['T_BRAKE', [7]], 8: ['T_TURRET', [8]], 9: ['T_GUN', [9]], 10: ['T_FIRE', [10]], 11: ['T_RESUME', [11]], 12: ['T_AVOID', [12]], 98: ['GU_WRECK', [0]] },
  apc1: APC_STATES, apc2: APC_STATES, apc3: APC_STATES,
  jet: {
    1: ['GU_SPAWN', [1]], 2: ['J_CRUISE', [2]], 3: ['J_FACE', [3]], 4: ['J_INBOUND', [4]], 5: ['J_TURN', [5]],
    6: ['J_LEVEL', [6]], 7: ['J_CLIMB', [7]], 8: ['J_ALT', [8]], 9: ['J_RETURN', [9]],
    12: ['J_AIM', [12]], 13: ['J_FIRE', [13]], 14: ['J_PULL', [14]], 99: ['GU_DEAD_FALL', [15, 16]],
  },
  cobra: {
    1: ['GU_SPAWN', [1]], 2: ['2', [2]], 3: ['3', [3]], 4: ['4', [4]], 5: ['5', [5]], 6: ['6', [6]],
    8: ['8', [8]], 9: ['9', [9]], 10: ['10', [10]], 11: ['11', [11]], 12: ['12', [12]], 13: ['13', [13]], 99: ['GU_DEAD_FALL', [14, 15]],
  },
  ch53: {
    0: ['0', [0]], 1: ['GU_SPAWN', [1]], ...Object.fromEntries(range(2, 12).map((n) => [n, [String(n), [n]]])), 99: ['GU_DEAD_FALL', [13, 14]],
  },
  c130: { 0: ['0', [0]], 1: ['GU_SPAWN', [1]], 2: ['2', [2, 3, 4]], 99: ['GU_DEAD_FALL', [5, 6]] },
  soldier: {
    0: ['SO_DEAD', [0]],
    1: ['SO_FALL', [1]], 2: ['SO_WALK', [0x13]], 3: ['SO_IDLE', [0x24]],
    4: ['SO_RIFLE', [0x1D, 0x1E, 0x1F, 0x25, 0x26]], 5: ['SO_CROUCH', [0x20, 0x21, 0x22, 0x27, 0x28]],
    6: ['SO_GRENADE', [0x23, 0x29]], 7: ['SO_DYING', range(0x3C, 0x45)], 8: ['SO_BLAST', range(0x46, 0x4A)],
    9: ['SO_EXIT', [5, 9]], 10: ['SO_LAND', [2]], 11: ['SO_CHOOSE', [0x11]], 12: ['SO_FAR', [0x12]], 13: ['SO_NEAR', [0x14]],
    14: ['SO_AIM', [0x15, 0x16]], 15: ['SO_STRAFE', [0x17, 0x18]], 16: ['SO_RUN', [0x19, 0x1A]], 17: ['SO_RECOVER', [0x1B, 0x1C]],
    18: ['SO_BURN', range(0x32, 0x3B)],
  },
};
const PROPERTY_KINDS = [...Object.keys(STATE_MAP), 'bomber', 'crate'];

export function mapState(kind, ent) {
  const st = typeof ent === 'number' ? ent : ent?.state;
  const table = STATE_MAP[kind];
  if (!table) return { key: String(st), name: String(st), orig: null, mappedKind: false };
  if (kind === 'c130' && st === 2 && Number.isInteger(ent?.i?.[0])) {
    const i0 = ent.i[0];
    return { key: `2:${i0}`, name: `2(i0=${i0})`, orig: i0 >= 0 && i0 <= 2 ? [2 + i0] : null, mappedKind: true };
  }
  const hit = table[st];
  return hit ? { key: String(st), name: hit[0], orig: hit[1], mappedKind: true } : { key: String(st), name: String(st), orig: null, mappedKind: true };
}

export function stateMatches(kind, origState, ent) {
  const m = mapState(kind, ent);
  return !m.mappedKind || Boolean(m.orig && m.orig.includes(origState));
}

// World position of an original entity. A parented entity (a hanging paratrooper: parent = the carrier slot, e.g. 0x126, position = offset in
// the carrier's frame, (0,-300,0) for the whole hang) is carrier position + R_y(yaw) * R_x(pitch) * R_z(roll) * offset.
// Reconstructed from pitch_deg/yaw_deg/roll_deg instead of stored m00..m22 because BH2.exe 0x403d8c perturbs m00..m22 with camera shake.
// shortcut: one level of parent only; a parented carrier returns null (reported, never matched).
export function worldPos(buf, t, d) {
  const e = d.entity, v = [e.pos_x, e.pos_y, e.pos_z];
  if (!(e.parent >= 0)) return { pos: v, parent: -1 };
  if (e.parent >= ENTITY_COUNT) return null;
  const p = decodeSlot(buf, t, e.parent).entity;
  if (p.parent >= 0) return null;
  const D2R = Math.PI / 180;
  const r = p.roll_deg * D2R, px = p.pitch_deg * D2R, yw = p.yaw_deg * D2R;
  const cr = Math.cos(r), sr = Math.sin(r), cp = Math.cos(px), sp = Math.sin(px), cy = Math.cos(yw), sy = Math.sin(yw);
  const x1 = v[0] * cr - v[1] * sr, y1 = v[0] * sr + v[1] * cr;
  const y2 = y1 * cp - v[2] * sp, z2 = y1 * sp + v[2] * cp;
  return { pos: [p.pos_x + x1 * cy + z2 * sy, p.pos_y + y2, p.pos_z - x1 * sy + z2 * cy], parent: e.parent };
}

// Which rand() call to blame on a tick where the rng states differ. The tick starts from equal rng states (earlier ticks matched), so the
// streams only part when the call counts differ: the first call one side makes and the other does not, i.e. index min(orig, ours).
// If ours made the extra call, orig has no call at that index and the last orig call is named instead. Equal counts: the first call.
// addrs = the orig return addresses in call order (v2 trace); null when there is no usable list.
export function divergingCall(origCalls, oursCalls, addrs) {
  if (!addrs || addrs.length === 0 || origCalls < 0) return null;
  let index = 0, note = '';
  if (oursCalls >= 0 && origCalls !== oursCalls) {
    if (oursCalls < origCalls) index = oursCalls;                       // orig's first extra call
    else { index = origCalls - 1; note = ', ours made an extra call after it'; }
  }
  if (index < 0 || index >= addrs.length) return null;
  return { index, addr: addrs[index], text: `orig caller ${nameOf(addrs[index]) ?? '0x' + addrs[index].toString(16)} (call ${index + 1} of ${origCalls}${note})` };
}

// ticks: path to ticks.bin or a Buffer. ours: { trace: [{rng, entities}], rand }.
// Soldiers compare every active entity in slot order (squads), other kinds only #0. firstDiv counts hanging troopers; firstDivLanded ignores
// the position of parented ones (the hang is a different model), so it shows the next divergence behind the hang.
// opts.ignoreYaw: do not compare yaw (the original writes the camera yaw into every soldier, 0x41401D; ours keeps no yaw for them)
export function diffTraces(ticks, oursResult, kind, opts = {}) {
  const buf = typeof ticks === 'string' ? readFileSync(ticks) : ticks;
  const { tickCount, recordSize } = parseTrace(buf);
  const n = Math.min(tickCount, oursResult.trace.length);
  const origRngs = [], callers = [];
  for (let i = 0; i < n; i++) {
    origRngs.push(buf.readUInt32LE(TRACE_HEADER_SIZE + i * recordSize + 4));
    callers.push(tickCallers(buf, i));
  }
  const origRand = randPerTick(origRngs, callers);
  const slots = slotsOfKind(kind === 'soldier' ? 'infantry' : kind);

  let matchedTicks = 0;
  let firstDiv = null, firstDivLanded = null;
  for (let t = 0; t < n && !(firstDiv && firstDivLanded); t++) {
    const oc = origRand[t]?.calls ?? 0;
    const mc = oursResult.rand[t]?.calls ?? 0;
    const mRng = oursResult.trace[t].rng >>> 0;
    const oe = slots.map((s) => decodeSlot(buf, t, s)).filter((d) => d.entity.active === 1);
    const me = oursResult.trace[t].entities.filter((e) => e.kind === kind);
    let reason = null, landed = null;
    if (origRngs[t] !== mRng) {   // the rng state compares the whole stream, not only the call count; -1 steps = unknown, never a match
      reason = `rng state: orig 0x${origRngs[t].toString(16)}, ours 0x${mRng.toString(16)}; rand calls/tick: orig ${oc < 0 ? 'unknown' : oc}, ours ${mc < 0 ? 'unknown' : mc}`;
      const dc = divergingCall(oc, mc, origRand[t]?.callers); if (dc) reason += ` (${dc.text})`; else if (oc === 0 && mc > 0 && callers[t]) reason += ' (orig made no rand call on this tick)';
      landed = reason;
    } else if (oe.length !== me.length) reason = landed = `${kind} active count: orig ${oe.length}, ours ${me.length}`;
    else {
      for (let i = 0; i < (kind === 'soldier' ? oe.length : Math.min(1, oe.length)) && !(reason && landed); i++) {
        const a = oe[i].entity, b = me[i], bp = b.pos ?? [];
        const w = worldPos(buf, t, oe[i]), hang = w?.parent >= 0, label = `${kind}#${i}`;
        const o = w ? w.pos : [NaN, NaN, NaN];
        let r = null;
        if (!w) r = `${label} unresolved frame: parent ${a.parent} is itself parented`;
        else if (!fin(...o, bp[0], bp[1], bp[2]) || (!hang && !opts.ignoreYaw && !fin(a.yaw_deg, b.yaw))) r = `${label} non-finite or missing value: orig (${o}) yaw ${a.yaw_deg}, ours (${bp}) yaw ${b.yaw}`;
        else if (o.some((v, k) => Math.abs(v - bp[k]) > POS_TOL)) r = `${label} pos${hang ? ` (orig world = carrier slot 0x${a.parent.toString(16)} frame + local offset)` : ''}: orig (${o.map(f1)}), ours (${bp.map(f1)})`;
        else if (!hang && !opts.ignoreYaw && angDiff(a.yaw_deg, b.yaw) > YAW_TOL) r = `${label} yaw: orig ${a.yaw_deg.toFixed(2)}, ours ${b.yaw.toFixed(2)}`;   // a hanging trooper's yaw is carrier-relative: not compared
        else if (b.state !== undefined && !opts.ignoreState && !stateMatches(kind, oe[i].state.state, b)) {
          r = `${label} state ours ${mapState(kind, b).name} (orig ${oe[i].state.state})`;
        }
        if (r) { reason ??= r; if (!hang) landed ??= r; }
      }
    }
    if (reason && !firstDiv) firstDiv = { tick: t, reason, origRandCalls: oc, oursRandCalls: mc };
    if (landed && !firstDivLanded) firstDivLanded = { tick: t, reason: landed, origRandCalls: oc, oursRandCalls: mc };
    if (!firstDiv) matchedTicks++;
  }
  const matchedLanded = firstDivLanded ? firstDivLanded.tick : n;
  return { n, matchedTicks, firstDiv, matchedLanded, firstDivLanded, origRand: origRand.slice(0, 15), oursRand: oursResult.rand.slice(0, 15) };
}

function loadSide(input) {
  if (Buffer.isBuffer(input) || (typeof input === 'string' && !input.endsWith('.json'))) {
    const buf = Buffer.isBuffer(input) ? input : readFileSync(input);
    const { tickCount, recordSize } = parseTrace(buf);
    return { type: 'orig', buf, tickCount, recordSize };
  }
  const j = typeof input === 'string' ? JSON.parse(readFileSync(input, 'utf8')) : input;
  return { type: 'ours', trace: j.trace, tickCount: j.trace.length, header: j.header };
}

// Spawn pose (x, z, heading) of a unit. NaN = not measured. A hanging trooper's heading is carrier-relative, so it is not measured.
const origPose = (buf, t, s) => {
  const d = decodeSlot(buf, t, s), w = worldPos(buf, t, d);
  if (!w) return { x: NaN, z: NaN, yaw: NaN };
  return { x: w.pos[0], z: w.pos[2], yaw: w.parent >= 0 ? NaN : d.entity.yaw_deg };
};
const oursPose = (e) => ({ x: e.pos?.[0] ?? NaN, z: e.pos?.[2] ?? NaN, yaw: e.yaw ?? NaN });

function extractUnits(side, kind, n) {
  const units = [];
  if (side.type === 'orig') {
    const slots = slotsOfKind(kind === 'soldier' ? 'infantry' : kind === 'crate' ? 'prize' : kind);
    for (const s of slots) {
      let cur = null;
      for (let t = 0; t < n; t++) {
        const rec = TRACE_HEADER_SIZE + t * side.recordSize;
        if (side.buf.readInt32LE(rec + TICK_PREFIX_SIZE + s * ENTITY_STRIDE + ACTIVE_OFF) === 1) {
          const st = side.buf.readInt32LE(rec + TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + s * STATE_STRIDE + STATE_OFF);
          const par = kind === 'crate' ? side.buf.readInt32LE(rec + TICK_PREFIX_SIZE + s * ENTITY_STRIDE + PARENT_OFF) : 0;
          if (cur && kind === 'crate' && cur.parent !== par) cur = null;   // fixed 4-slot crate ring overwrites in place while active stays 1
          if (!cur) { cur = { spawnTick: t, slot: s, parent: par, runs: [], pose: origPose(side.buf, t, s) }; units.push(cur); }
          if (!cur.runs.length || cur.runs[cur.runs.length - 1].state !== st) cur.runs.push({ state: st, orig: [st], name: String(st), firstTick: t });
        } else cur = null;
      }
    }
  } else {
    const bySlot = new Map();
    for (let t = 0; t < n; t++) {
      const ents = (side.trace[t]?.entities ?? []).filter((e) => e.kind === kind && e.active !== false && e.active !== 0);
      const seen = new Set();
      ents.forEach((e, idx) => {
        const key = e.slot ?? -(idx + 1);
        seen.add(key);
        let cur = bySlot.get(key);
        if (cur && kind === 'crate' && cur.parent !== e.parent) cur = null;
        if (!cur) { cur = { spawnTick: t, slot: e.slot ?? idx, parent: e.parent, runs: [], pose: oursPose(e) }; bySlot.set(key, cur); units.push(cur); }
        const m = mapState(kind, e);
        if (!cur.runs.length || cur.runs[cur.runs.length - 1].key !== m.key) cur.runs.push({ ...m, rawState: e.state, firstTick: t });
      });
      for (const key of bySlot.keys()) if (!seen.has(key)) bySlot.delete(key);
    }
  }
  return units.sort((a, b) => a.spawnTick - b.spawnTick || a.slot - b.slot);
}

function canMatchSeq(oursRuns, origRuns, oi = 0, mi = 0, memo = new Set()) {
  if (oi === oursRuns.length && mi === origRuns.length) return true;
  if (oi === oursRuns.length || mi === origRuns.length) return false;
  const k = (oi << 16) | mi;
  if (memo.has(k)) return false;
  const allowed = oursRuns[oi].orig;
  if (allowed) {
    for (let j = mi; j < origRuns.length && allowed.includes(origRuns[j].state); j++) {
      if (canMatchSeq(oursRuns, origRuns, oi + 1, j + 1, memo)) return true;
    }
  }
  memo.add(k);
  return false;
}

function firstSeqMismatch(oursRuns, origRuns) {
  let oi = 0, mi = 0;
  while (oi < oursRuns.length && mi < origRuns.length) {
    const allowed = oursRuns[oi].orig;
    if (!allowed || !allowed.includes(origRuns[mi].state)) {
      return `state ours ${oursRuns[oi].name} (orig ${origRuns[mi].state}) @orig t=${origRuns[mi].firstTick}, ours t=${oursRuns[oi].firstTick}`;
    }
    while (mi < origRuns.length && allowed.includes(origRuns[mi].state)) mi++;
    oi++;
  }
  if (mi < origRuns.length) return `state ours <end> (orig ${origRuns[mi].state}) @orig t=${origRuns[mi].firstTick}`;
  return `state ours ${oursRuns[oi].name} (orig <end>) @ours t=${oursRuns[oi].firstTick}`;
}

function compareUnitSeqs(aType, aRuns, bType, bRuns) {
  if (aType === bType) {
    const fld = aType === 'orig' ? 'state' : 'key';
    const k = aRuns.findIndex((r, i) => bRuns[i]?.[fld] !== r[fld]);
    if (k >= 0) return `state ${aType} ${aRuns[k].name} vs ${bRuns[k]?.name ?? '<end>'}`;
    return bRuns.length > aRuns.length ? `state ${aType} <end> vs ${bRuns[aRuns.length].name}` : null;
  }
  const [origRuns, oursRuns] = aType === 'orig' ? [aRuns, bRuns] : [bRuns, aRuns];
  return canMatchSeq(oursRuns, origRuns) ? null : firstSeqMismatch(oursRuns, origRuns);
}

function spotlightFlag(side, n) {
  if (side.type === 'orig') return n > 0 ? side.buf.readInt32LE(TRACE_HEADER_SIZE + Math.min(1, n - 1) * side.recordSize + TICK_PREFIX_SIZE + 1 * ENTITY_STRIDE + ACTIVE_OFF) === 1 : undefined;
  return side.header?.t1?.spotlight;
}

// Property comparison: flags (spotlight, and daytime/enemy_total when both sides carry t1), per-kind unit counts, spawn ticks, spawn pose (x, z, heading; SPEC-DEBUG-105), and mapped state sequences.
export function diffProperties(origInput, oursInput, opts = {}) {
  const a = loadSide(origInput), b = loadSide(oursInput);
  const n = Math.min(a.tickCount, b.tickCount);
  const kinds = opts.kinds ?? PROPERTY_KINDS;
  const diffs = [];
  const flags = {};
  const spA = spotlightFlag(a, n), spB = spotlightFlag(b, n);
  if (spA !== undefined && spB !== undefined) {
    flags.spotlight = { orig: spA, ours: spB, match: spA === spB };
    if (spA !== spB) diffs.push(`flag spotlight: orig ${spA}, ours ${spB}`);
  }
  for (const f of ['daytime', 'enemy_total']) {
    const va = a.header?.t1?.[f], vb = b.header?.t1?.[f];
    if (va !== undefined && vb !== undefined) {
      flags[f] = { orig: va, ours: vb, match: va === vb };
      if (va !== vb) diffs.push(`flag ${f}: orig ${va}, ours ${vb}`);
    }
  }
  const byKind = {};
  for (const kind of kinds) {
    const au = extractUnits(a, kind, n), bu = extractUnits(b, kind, n);
    if (au.length === 0 && bu.length === 0) continue;
    const kindDiffs = [];
    if (au.length !== bu.length) kindDiffs.push(`${kind} count: orig ${au.length}, ours ${bu.length}`);
    const m = Math.min(au.length, bu.length);
    for (let i = 0; i < m; i++) {
      if (au[i].spawnTick !== bu[i].spawnTick) kindDiffs.push(`${kind}#${i} spawn tick: orig ${au[i].spawnTick}, ours ${bu[i].spawnTick}`);
      const pa = au[i].pose, pb = bu[i].pose, at = `${kind}#${i}`;
      if (!fin(pa.x, pa.z, pb.x, pb.z)) kindDiffs.push(`${at} spawn position not measured: orig (${f1(pa.x)}, ${f1(pa.z)}), ours (${f1(pb.x)}, ${f1(pb.z)})`);
      else if (Math.abs(pa.x - pb.x) > (kind === 'soldier' || kind === 'crate' ? SOLDIER_POS_TOL : POS_TOL) || Math.abs(pa.z - pb.z) > (kind === 'soldier' || kind === 'crate' ? SOLDIER_POS_TOL : POS_TOL)) kindDiffs.push(`${at} spawn position: orig (${f1(pa.x)}, ${f1(pa.z)}), ours (${f1(pb.x)}, ${f1(pb.z)})`);
      // SPEC-DEBUG-105 / LVL-26: soldier heading skipped (orig stores camera yaw there, not a facing); crates have no heading
      if (kind !== 'soldier' && kind !== 'crate') {
        if (!fin(pa.yaw, pb.yaw)) kindDiffs.push(`${at} spawn heading not measured: orig ${f1(pa.yaw)}, ours ${f1(pb.yaw)}`);
        else if (angDiff(pa.yaw, pb.yaw) > SPAWN_YAW_TOL) kindDiffs.push(`${at} spawn heading: orig ${pa.yaw.toFixed(2)}, ours ${pb.yaw.toFixed(2)}`);
      }
      if (STATE_MAP[kind]) {
        const sm = compareUnitSeqs(a.type, au[i].runs, b.type, bu[i].runs);
        if (sm) kindDiffs.push(`${kind}#${i} ${sm}`);
      }
    }
    byKind[kind] = { origCount: au.length, oursCount: bu.length, origSpawns: au.map((u) => u.spawnTick), oursSpawns: bu.map((u) => u.spawnTick), match: kindDiffs.length === 0, diffs: kindDiffs };
    diffs.push(...kindDiffs);
  }
  return { n, ok: diffs.length === 0, flags, kinds: byKind, diffs };
}

function main(argv) {
  const [mode, a, b, arg3] = argv;
  if (mode === 'property' && a && b) {
    const ki = argv.indexOf('--kinds');
    const kinds = ki >= 0 && argv[ki + 1] ? argv[ki + 1].split(',') : undefined;
    const r = diffProperties(a, b, { kinds });
    for (const [k, v] of Object.entries(r.flags)) console.log(`flag ${k}: orig ${v.orig}, ours ${v.ours} (${v.match ? 'ok' : 'DIFF'})`);
    for (const [k, v] of Object.entries(r.kinds)) console.log(`${k}: count ${v.origCount}/${v.oursCount}, spawns [${v.origSpawns}] vs [${v.oursSpawns}], ${v.match ? 'match' : v.diffs[0]}`);
    if (!r.ok && r.diffs.length) console.log(`diffs (${r.diffs.length}): ${r.diffs.join('; ')}`);
    return r.ok ? 0 : 1;
  }
  if (mode === 'lockstep' && a && b && arg3) {
    const ours = b.endsWith('.json') ? JSON.parse(readFileSync(b, 'utf8')) : { trace: [], rand: [] };
    const r = diffTraces(a, ours, arg3, { ignoreYaw: argv.includes('--ignore-yaw') });
    console.log(`${arg3}: ${r.matchedTicks}/${r.n}` + (r.firstDiv ? ` t=${r.firstDiv.tick}: ${r.firstDiv.reason}` : ''));
    return r.firstDiv ? 1 : 0;
  }
  console.error('usage: diff.mjs property <orig.bin> <ours.json|ours.bin> [--kinds k1,k2]\n       diff.mjs lockstep <orig.bin> <ours.json> <kind> [--ignore-yaw]');
  return 2;
}

if (process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1]) {
  process.exitCode = main(process.argv.slice(2));
}
