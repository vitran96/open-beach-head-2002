// Which original AI states a kind reaches in a trace (T1-c). State numbers here are the ORIGINAL's (jump-table index, `orig N`), read from the
// state record of every active slot of the kind; ours are named elsewhere (L30).
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { parseTrace, decodeSlot } from '../decode.mjs';
import { slotsOfKind } from '../layout.mjs';

// -> { states: { N: { ticks, first } }, maxAbsX, maxAbsZ, activeTicks }
// ticks = slot-ticks spent in orig state N (all active slots of the kind), first = first tick any slot is in it.
// max abs X / Z = how far a slot got from the origin (apcbox: "leaves the 10000 box").
export function stateHistogram(ticks, kind) {
  const buf = typeof ticks === 'string' ? readFileSync(ticks) : ticks;
  const { tickCount } = parseTrace(buf);
  const slots = slotsOfKind(kind === 'soldier' ? 'infantry' : kind);
  const states = {};
  let maxAbsX = 0, maxAbsZ = 0, activeTicks = 0;
  for (let t = 0; t < tickCount; t++) {
    let any = false;
    for (const s of slots) {
      const d = decodeSlot(buf, t, s);
      if (d.entity.active !== 1) continue;
      any = true;
      const h = (states[d.state.state] ??= { ticks: 0, first: t });
      h.ticks++;
      if (d.entity.parent < 0) { maxAbsX = Math.max(maxAbsX, Math.abs(d.entity.pos_x)); maxAbsZ = Math.max(maxAbsZ, Math.abs(d.entity.pos_z)); }
    }
    if (any) activeTicks++;
  }
  return { states, maxAbsX, maxAbsZ, activeTicks };
}

// "orig 9: 120t @401, orig 12: 30t @530" in state order.
export const formatHistogram = (h) => Object.entries(h.states).sort((a, b) => a[0] - b[0])
  .map(([s, v]) => `orig ${s} (0x${Number(s).toString(16)}): ${v.ticks}t @${v.first}`).join(', ');

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const [file, kind] = process.argv.slice(2);
  if (!file || !kind) { console.error('usage: node tools/trace/metrics/states.mjs <ticks.bin> <kind>'); process.exit(2); }
  const h = stateHistogram(file, kind);
  console.log(formatHistogram(h));
  console.log(`max |x| ${h.maxAbsX.toFixed(0)}, max |z| ${h.maxAbsZ.toFixed(0)}, ticks with an active ${kind}: ${h.activeTicks}`);
}
