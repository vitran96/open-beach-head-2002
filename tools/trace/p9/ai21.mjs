// AI-21 check: dump tank and turret state transitions on lock-tank-shot-s1..2 traces.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import { open, openExtra } from './lib.mjs';
for (const s of [1,2]) {
  const d = `out/trace/lock-tank-shot-s${s}`;
  const T = open(d + '/ticks.bin'), X = openExtra(d + '/extra.bin');
  let prevS = null, log = [], tur = null, enemy0 = null;
  for (let i = 0; i < T.n; i++) { const r = T.tick(i); const e = T.ent(r, 0x25), st = T.st(r, 0x25).state, tu = T.ent(r, 0x31);
    const g = X.g(X.rec(i));
    if (i === 1) enemy0 = g.enemy;
    const key = `${e.active}/${st}/${tu.active}/${g.enemy}`;
    if (key !== prevS) { log.push(`  t${i}: tank active ${e.active} state ${st} turret(0x31) active ${tu.active} ENEMY ${g.enemy} pos (${e.x.toFixed(0)},${e.z.toFixed(0)})`); prevS = key; } }
  console.log(`s${s}: ${T.n} ticks, extra ${X.n} recs`); log.forEach(l => console.log(l)); T.close(); X.close();
}
