// AI-19b probe: inspect shell hits and unit states on lvl-4/32/79 original traces.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import { open, openExtra } from './lib.mjs';
const SH = 56 + 80*40, D = 'out/trace';
const rd = (r, s) => { const o = SH + s*40; return { a: r.readInt32LE(o), p: [r.readFloatLE(o+12), r.readFloatLE(o+16), r.readFloatLE(o+20)], v: [r.readFloatLE(o+24), r.readFloatLE(o+28), r.readFloatLE(o+32)] }; };
const cases = [[4,2,868,0,80],[4,2,1082,4,38],[4,2,1243,0,38],[4,2,1388,2,38],[32,2,1506,3,38],[32,2,1638,4,38],[32,3,777,2,83],[32,3,787,3,83],[79,1,1060,1,37]];
for (const [L, sd, i, s, u] of cases) {
  const dir = `${D}/lvl-${L}-s${sd}`; const T = open(dir + '/ticks.bin'), X = openExtra(dir + '/extra.bin');
  const sh = rd(X.rec(i-1), s), p1 = sh.p.map((c,k)=>c+sh.v[k]);
  const out = [];
  for (let j = i-2; j <= i+2; j++) { const r = T.tick(j), e = T.ent(r, u), st = T.st(r, u); const g = X.g(X.rec(j));
    out.push(`t${j}: unit act ${e.active} st ${st.state} pos(${e.x.toFixed(0)},${e.y.toFixed(0)},${e.z.toFixed(0)}) ENEMY ${g.enemy} shield ${g.shield}`); }
  console.log(`L${L} s${sd} t${i} shell ${s}: p0 (${sh.p.map(x=>x.toFixed(0))}) vel (${sh.v.map(x=>x.toFixed(0))}) p1 (${p1.map(x=>x.toFixed(0))}) dist to player(0,800,0) p1 ${Math.hypot(p1[0],p1[1]-800,p1[2]).toFixed(0)}\n   ` + out.join('\n   '));
  T.close(); X.close(); }
