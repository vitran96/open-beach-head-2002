// RUL-12 check: count crate activations and respawn-while-active on 0x1C6..0x1D5.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import fs from 'node:fs';
import { open } from './lib.mjs';
const D = 'out/trace';
const dirs = [...[1,2,3,4,5].map(s => `lock-c130-s${s}`), ...[1,2,3,4,5].map(s => `lock-squad-s${s}`), ...fs.readdirSync(D).filter(x => /^lvl-\d+-s\d$/.test(x))];
const tot = { act: Array(16).fill(0), over: Array(16).fill(0) }; const rows = [];
for (const d of dirs) { const f = `${D}/${d}/ticks.bin`; if (!fs.existsSync(f)) continue; const T = open(f); let prev = null; const act = Array(16).fill(0), over = Array(16).fill(0), maxLive = []; let live = 0, maxl = 0;
  for (let i = 0; i < T.n; i++) { const r = T.tick(i); const cur = []; live = 0;
    for (let k = 0; k < 16; k++) { const e = T.ent(r, 0x1c6 + k); cur.push(e); if (e.active === 1) live++; if (prev) { const p = prev[k]; if (e.active === 1 && p.active !== 1) act[k]++; else if (e.active === 1 && p.active === 1 && Math.hypot(e.x - p.x, e.z - p.z) > 600) over[k]++; } }
    maxl = Math.max(maxl, live); prev = cur; }
  T.close(); if (act.some(Boolean)) rows.push(`${d}: activations per slot ${act.join(',')} | respawn-while-active ${over.reduce((a,b)=>a+b,0)} | max simultaneous ${maxl}`); act.forEach((v,k)=>tot.act[k]+=v); over.forEach((v,k)=>tot.over[k]+=v); }
rows.forEach(r => console.log(r)); console.log('TOTAL activations per slot (0x1C6..0x1D5):', tot.act.join(','), ' respawn-while-active:', tot.over.join(','));
