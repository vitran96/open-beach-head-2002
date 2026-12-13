// AI-21b check: dump ammo changes and tank wreck phase on lock-tank-shot-s1..2 traces.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import { open, openExtra } from './lib.mjs';
for (const s of [1,2]) {
  const d = `out/trace/lock-tank-shot-s${s}`;
  const T = open(d + '/ticks.bin'), X = openExtra(d + '/extra.bin'); let last = null; const ev = [];
  for (let i = 0; i < T.n; i++) { const g = X.g(X.rec(i)); const k = g.ammo.join(','); if (k !== last) { if (last) ev.push(`t${i}:${k}`); last = k; } }
  console.log(`s${s} ammo(bullets,shells,missiles,flares) changes: first ${ev[0]} ... last ${ev[ev.length-1]} count ${ev.length}`);
  const r = T.tick(449), e = T.ent(r, 0x25); console.log(`  final tank active ${e.active} state ${T.st(r,0x25).state} ENEMY ${X.g(X.rec(449)).enemy} shield ${X.g(X.rec(449)).shield}`);
  // wreck phase: state-0 ticks and speed? print state 98? 
  let w = 0; for (let i = 0; i < T.n; i++) { const r2 = T.tick(i); if (T.ent(r2,0x25).active===1 && T.st(r2,0x25).state===0) w++; } console.log(`  ticks with tank active & state 0: ${w}`);
  T.close(); X.close();
}
