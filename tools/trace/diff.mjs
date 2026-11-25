#!/usr/bin/env node
// Compare BH2.exe trace (ticks.bin) vs ours (ours.mjs) for FT-30/31/32.
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { parseTrace, decodeSlot } from './decode.mjs';
import { slotsOfKind } from './layout.mjs';
import { randPerTick } from './metrics/rand.mjs';

export function diffTraces(ticksBinPath, oursResult, kind) {
  const buf = readFileSync(ticksBinPath);
  const { tickCount } = parseTrace(buf);
  const n = Math.min(tickCount, oursResult.trace.length);
  const origRngs = [];
  for (let i = 0; i < n; i++) {
    origRngs.push(buf.readUInt32LE(28 + i * (8 + 650 * 132 + 650 * 124) + 4));
  }
  const origRand = randPerTick(origRngs);
  const slots = slotsOfKind(kind === 'soldier' ? 'infantry' : kind);

  let matchedTicks = 0;
  let firstDiv = null;
  for (let t = 0; t < n; t++) {
    const oc = origRand[t]?.calls ?? 0;
    const mc = oursResult.rand[t]?.calls ?? 0;
    const oe = slots.map((s) => decodeSlot(buf, t, s)).filter((d) => d.entity.active === 1);
    const me = oursResult.trace[t].entities.filter((e) => e.kind === kind);
    let reason = null;
    if (t > 0 && oc !== mc) reason = `rand calls/tick: orig ${oc}, ours ${mc}`;
    else if (oe.length !== me.length) reason = `${kind} active count: orig ${oe.length}, ours ${me.length}`;
    else if (oe.length > 0 && me.length > 0) {
      const a = oe[0], b = me[0];
      const dx = Math.abs(a.entity.x - b.pos[0]), dy = Math.abs(a.entity.y - b.pos[1]), dz = Math.abs(a.entity.z - b.pos[2]);
      if (dx > 1.0 || dy > 1.0 || dz > 1.0) reason = `${kind}#0 pos: orig (${a.entity.x.toFixed(1)},${a.entity.y.toFixed(1)},${a.entity.z.toFixed(1)}), ours (${b.pos[0].toFixed(1)},${b.pos[1].toFixed(1)},${b.pos[2].toFixed(1)})`;
      else if (Math.abs(a.entity.yaw - b.yaw) > 0.5) reason = `${kind}#0 yaw: orig ${a.entity.yaw.toFixed(2)}, ours ${b.yaw.toFixed(2)}`;
    }
    if (reason) {
      firstDiv = { tick: t, reason, origRandCalls: oc, oursRandCalls: mc };
      break;
    }
    matchedTicks++;
  }
  return { n, matchedTicks, firstDiv, origRand: origRand.slice(0, 15), oursRand: oursResult.rand.slice(0, 15) };
}
