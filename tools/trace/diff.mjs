#!/usr/bin/env node
// Compare BH2.exe trace (ticks.bin) vs ours (ours.mjs) for FT-30/31/32.
import { readFileSync } from 'node:fs';
import { parseTrace, decodeSlot } from './decode.mjs';
import { slotsOfKind, TRACE_HEADER_SIZE, TICK_RECORD_SIZE } from './layout.mjs';
import { randPerTick } from './metrics/rand.mjs';
import { nameOf } from './names.mjs';

const POS_TOL = 1.0, YAW_TOL = 0.5;
const fin = (...v) => v.every(Number.isFinite);
const angDiff = (a, b) => { const d = Math.abs(a - b) % 360; return Math.min(d, 360 - d); };
const f1 = (v) => (Number.isFinite(v) ? v.toFixed(1) : String(v));

// ticks: path to ticks.bin or a Buffer. ours: { trace: [{rng, entities}], rand }.
export function diffTraces(ticks, oursResult, kind) {
  const buf = typeof ticks === 'string' ? readFileSync(ticks) : ticks;
  const { tickCount } = parseTrace(buf);
  const n = Math.min(tickCount, oursResult.trace.length);
  const origRngs = [];
  for (let i = 0; i < n; i++) origRngs.push(buf.readUInt32LE(TRACE_HEADER_SIZE + i * TICK_RECORD_SIZE + 4));
  const origRand = randPerTick(origRngs);
  const slots = slotsOfKind(kind === 'soldier' ? 'infantry' : kind);

  let matchedTicks = 0;
  let firstDiv = null;
  for (let t = 0; t < n; t++) {
    const oc = origRand[t]?.calls ?? 0;
    const mc = oursResult.rand[t]?.calls ?? 0;
    const mRng = oursResult.trace[t].rng >>> 0;
    const oe = slots.map((s) => decodeSlot(buf, t, s)).filter((d) => d.entity.active === 1);
    const me = oursResult.trace[t].entities.filter((e) => e.kind === kind);
    let reason = null;
    if (origRngs[t] !== mRng) {   // the rng state compares the whole stream, not only the call count; -1 steps = unknown, never a match
      reason = `rng state: orig 0x${origRngs[t].toString(16)}, ours 0x${mRng.toString(16)}; rand calls/tick: orig ${oc < 0 ? 'unknown' : oc}, ours ${mc < 0 ? 'unknown' : mc}`;
      const c = origRand[t]?.caller; if (c) reason += ` (orig caller ${nameOf(c) ?? '0x' + c.toString(16)})`;
    } else if (oe.length !== me.length) reason = `${kind} active count: orig ${oe.length}, ours ${me.length}`;
    else if (oe.length > 0) {
      const a = oe[0].entity, b = me[0];
      const bp = b.pos ?? [], o = [a.pos_x, a.pos_y, a.pos_z];
      if (!fin(...o, bp[0], bp[1], bp[2], a.yaw_deg, b.yaw)) reason = `${kind}#0 non-finite or missing value: orig (${o}) yaw ${a.yaw_deg}, ours (${bp}) yaw ${b.yaw}`;
      else if (o.some((v, i) => Math.abs(v - bp[i]) > POS_TOL)) reason = `${kind}#0 pos: orig (${o.map(f1)}), ours (${bp.map(f1)})`;
      else if (angDiff(a.yaw_deg, b.yaw) > YAW_TOL) reason = `${kind}#0 yaw: orig ${a.yaw_deg.toFixed(2)}, ours ${b.yaw.toFixed(2)}`;
    }
    if (reason) {
      firstDiv = { tick: t, reason, origRandCalls: oc, oursRandCalls: mc };
      break;
    }
    matchedTicks++;
  }
  return { n, matchedTicks, firstDiv, origRand: origRand.slice(0, 15), oursRand: oursResult.rand.slice(0, 15) };
}
