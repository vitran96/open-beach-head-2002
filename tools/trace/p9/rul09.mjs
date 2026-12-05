import { open, openExtra, slotsOfKind } from './lib.mjs';
const D = 'out/trace';
for (const sc of ['ch53', 'ch53-long']) for (const s of [1, 2, 3, 4, 5]) {
  const X = openExtra(`${D}/lock-${sc}-s${s}/extra.bin`), T = open(`${D}/lock-${sc}-s${s}/ticks.bin`); const ev = []; let prev = null, soldiersMax = 0, dead = 0;
  for (let i = 0; i < Math.min(X.n, T.n); i++) { const g = X.g(X.rec(i)); if (g.enemy !== prev) { if (prev !== null) ev.push(`t${i}:${prev}->${g.enemy}`); prev = g.enemy; } }
  // soldiers released: count infantry slots that became active
  const seen = new Set(); for (let i = 0; i < T.n; i++) { const r = T.tick(i); for (const sl of slotsOfKind('infantry')) if (T.ent(r, sl).active === 1) seen.add(sl); }
  console.log(`${sc} s${s}: ENEMY start ${X.g(X.rec(1)).enemy}, changes ${ev.length}: ${ev.join(' ')} | soldiers ever active ${seen.size}`);
  X.close(); T.close(); }
