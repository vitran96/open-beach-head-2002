// AI-18 check: count active infantry in state 0 (dead) across lock-apcbox-s1..5 traces.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import { open, slotsOfKind } from './lib.mjs';
for (const s of [1,2,3,4,5]) {
  const f = `out/trace/lock-apcbox-s${s}/ticks.bin`; const T = open(f);
  const inf = slotsOfKind('infantry'); let deadAct = 0, first = -1, maxDead = 0, longest = {};
  const run = {};
  for (let i = 0; i < T.n; i++) { const r = T.tick(i); let c = 0;
    for (const sl of inf) { const e = T.ent(r, sl); if (e.active === 1 && T.st(r, sl).state === 0) { c++; run[sl] = (run[sl]||0)+1; longest[sl] = Math.max(longest[sl]||0, run[sl]); if (first < 0) first = i; } else run[sl] = 0; }
    maxDead = Math.max(maxDead, c); }
  console.log(`s${s}: ticks ${T.n} first active-state0 soldier tick ${first} max simultaneous ${maxDead} longest run`, JSON.stringify(Object.entries(longest).sort((a,b)=>b[1]-a[1]).slice(0,3)));
  T.close();
}
