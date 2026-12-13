// RUL-04 check: report first shield<=0 tick and final state across lvl-*-s* traces.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import fs from 'node:fs';
import { openExtra } from './lib.mjs';
const D = 'out/trace';
const rows = [];
for (const d of fs.readdirSync(D).filter(x => /^lvl-\d+-s\d$/.test(x)).sort((a,b)=>Number(a.split('-')[1])-Number(b.split('-')[1])||a.localeCompare(b))) {
  const f = `${D}/${d}/extra.bin`; if (!fs.existsSync(f)) continue; const X = openExtra(f); let z = -1, minS = 1e9, enemy0 = -1, last = X.n - 1;
  for (let i = 0; i < X.n; i++) { const g = X.g(X.rec(i)); if (i > 1 && g.shield <= 0 && z < 0) z = i; if (g.shield < minS) minS = g.shield; if (i === 1) enemy0 = g.enemy; }
  const gl = X.g(X.rec(last)); rows.push({ d, n: X.n, z, delta: z >= 0 ? last - z : null, lastShield: gl.shield, lastEnemy: gl.enemy });
  X.close(); }
for (const r of rows) console.log(`${r.d}: ticks ${r.n} shield<=0 at ${r.z} last rec ${r.n-1} delta ${r.delta} lastShield ${r.lastShield} lastEnemy ${r.lastEnemy}`);
