#!/usr/bin/env node
// Compare BH2.exe trace (ticks.bin) vs ours (ours.mjs) for FT-30/31/32.
import { readFileSync } from 'node:fs';
import { parseTrace, decodeSlot, tickCallers } from './decode.mjs';
import { slotsOfKind, TRACE_HEADER_SIZE, ENTITY_COUNT } from './layout.mjs';
import { randPerTick } from './metrics/rand.mjs';
import { nameOf } from './names.mjs';

const POS_TOL = 1.0, YAW_TOL = 0.5;
const fin = (...v) => v.every(Number.isFinite);
const angDiff = (a, b) => { const d = Math.abs(a - b) % 360; return Math.min(d, 360 - d); };
const f1 = (v) => (Number.isFinite(v) ? v.toFixed(1) : String(v));

// World position of an original entity. A parented entity (a hanging paratrooper: parent = the carrier slot, e.g. 0x126, position = offset in
// the carrier's frame, (0,-300,0) for the whole hang) is carrier position + M * offset; M = the carrier's stored 3x3 column-basis matrix
// (Z -> X -> Y rotation, Col 2 = -forward; layout.mjs). Checked on squad seed 1 t208..: the step of the soldier's render position per tick has the
// length of the step of this world position (12.9), not the 10.0 of the offset alone.
// shortcut: one level of parent only; a parented carrier returns null (reported, never matched).
export function worldPos(buf, t, d) {
  const e = d.entity, v = [e.pos_x, e.pos_y, e.pos_z];
  if (!(e.parent >= 0)) return { pos: v, parent: -1 };
  if (e.parent >= ENTITY_COUNT) return null;
  const p = decodeSlot(buf, t, e.parent).entity;
  if (p.parent >= 0) return null;
  const m = [p.m00, p.m01, p.m02, p.m10, p.m11, p.m12, p.m20, p.m21, p.m22];
  const base = [p.pos_x, p.pos_y, p.pos_z];
  return { pos: base.map((b, r) => b + m[r * 3] * v[0] + m[r * 3 + 1] * v[1] + m[r * 3 + 2] * v[2]), parent: e.parent };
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
