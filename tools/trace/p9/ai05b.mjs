// AI-05b probe: dump tank/APC avoidance state and turn rates on lock-tank-apc-s4.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import { open } from './lib.mjs';
import { TICK_PREFIX_SIZE, ENTITY_COUNT, ENTITY_STRIDE, STATE_STRIDE } from '../layout.mjs';
const T = open('out/trace/lock-tank-apc-s4/ticks.bin');
const sf = (r, s, off) => r.readFloatLE(TICK_PREFIX_SIZE + ENTITY_COUNT*ENTITY_STRIDE + s*STATE_STRIDE + off);
for (const [sl, from, to] of [[77, 816, 822], [37, 1005, 1010], [77, 645, 650]]) for (let i = from; i <= to; i++) { const r = T.tick(i); const e = T.ent(r, sl), st = T.st(r, sl);
  const o = sl === 77 ? 37 : 77; const eo = T.ent(r, o);
  console.log(`rec ${i} tick ${r.readUInt32LE(0)} slot ${sl} state ${st.state} rate(+0x44 target) ${sf(r,sl,0x44).toFixed(2)} f40 ${sf(r,sl,0x40).toFixed(2)} yaw ${e.yaw.toFixed(2)} pos (${e.x.toFixed(1)},${e.z.toFixed(1)}) other dx ${(eo.x-e.x).toFixed(1)} dz ${(eo.z-e.z).toFixed(1)} rng ${r.readUInt32LE(4)}`); }
