// AI-19 compare (L32 s2): tank 40's shell kills tank 38 at t1506 (ENEMY 214 -> 204); the wreck stops the shell alive at t1637 at t1638.
// node tools/trace/p9/ai19.mjs [--ours out/trace/lvl-32-s2/ours.json] [--orig out/trace/lvl-32-s2] [--survey]   exit 1 on any mismatch.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import fs from 'node:fs';
import { open, openExtra, slotsOfKind } from './lib.mjs';
const argv = process.argv.slice(2), arg = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);   // --ours, --orig, --survey
const SH = 56 + 80*40, D = 'out/trace';
const classes = [['tank',slotsOfKind('tank'),500],['apc',[...slotsOfKind('apc1'),...slotsOfKind('apc2'),...slotsOfKind('apc3')],500],['ch53',slotsOfKind('ch53'),900],['carrier',Array.from({length:0x165-0x126+1},(_, i)=>0x126+i),700]];
const rd = (r, s) => { const o = SH + s*40; return { a: r.readInt32LE(o), p: [r.readFloatLE(o+12), r.readFloatLE(o+16), r.readFloatLE(o+20)], v: [r.readFloatLE(o+24), r.readFloatLE(o+28), r.readFloatLE(o+32)] }; };
const KILL = 1506, STOP = 1638;
const origDir = arg('--orig', 'out/trace/lvl-32-s2');
const origFacts = () => {
  const X = openExtra(origDir + '/extra.bin'), enemy = [], shell = [];
  for (let i = 0; i < X.n; i++) { const r = X.rec(i); enemy.push(X.g(r).enemy); shell.push(rd(r, 4)); }
  X.close();
  let stop = -1; if (shell[STOP-1].a === 1) for (let i = STOP; i < shell.length; i++) if (shell[i].a !== 1) { stop = i; break; }
  return { enemy, kill: enemy.findIndex((e, i) => i > 0 && enemy[i-1] === 214 && e === 204), stop, at: shell[STOP-1].p };
};
const oursFacts = (j, at) => {
  const en = j.trace.map(r => r.enemy), live = (t) => (j.trace[t]?.entities ?? []).filter(e => e.kind === 'eshell' && e.active);
  const best = live(STOP-1).map(e => ({ e, d: Math.hypot(...e.pos.map((c, k) => c - at[k])) })).sort((a, b) => a.d - b.d)[0];
  let stop = -1;
  if (best && best.d < 10) for (let t = STOP; t < j.trace.length; t++) if (!live(t).some(e => e.slot === best.e.slot)) { stop = t; break; }
  return { enemy: en, kill: en.findIndex((e, t) => t > 0 && en[t-1] === 214 && e === 204), stop };
};
const o = origFacts(), u = oursFacts(JSON.parse(fs.readFileSync(arg('--ours', 'out/trace/lvl-32-s2/ours.json'), 'utf8')), o.at);
const rows = [
  ['kill tick (first ENEMY 214 -> 204)', u.kill, o.kill, KILL],
  ['ENEMY at kill', `${u.enemy[KILL-1]} -> ${u.enemy[KILL]}`, `${o.enemy[KILL-1]} -> ${o.enemy[KILL]}`, '214 -> 204'],
  ['wreck stops shell 4 (t1637 life)', u.stop, o.stop, STOP],
];
console.log('item | ours | orig | expected | result');
let bad = 0;
for (const [name, ours, orig, exp] of rows) {
  const ok = String(ours) === String(exp) && String(orig) === String(exp); if (!ok) bad++;
  console.log(`${name} | ${ours} | ${orig} | ${exp} | ${ok ? 'PASS' : 'FAIL'}`);
}
process.exitCode = bad ? 1 : 0;
if (argv.includes('--survey')) for (const L of [4, 32, 79]) for (const sd of [1,2,3]) {
  const dir = `${D}/lvl-${L}-s${sd}`; const T = open(dir + '/ticks.bin'), X = openExtra(dir + '/extra.bin'); const n = Math.min(T.n, X.n);
  let ends = 0, enemyShells = 0, playerShells = 0, hitsOther = [], playerHits = 0, lastX = null; const born = {};
  for (let i = 1; i < n; i++) { const r0 = X.rec(i-1); const snap0 = [...Array(6).keys()].map(s => rd(r0, s)); const snap1 = [...Array(6).keys()].map(s => rd(X.rec(i), s));
    for (let s = 0; s < 6; s++) {
      if (snap1[s].a === 1 && snap0[s].a !== 1) { const p = snap1[s].p; const near = Math.hypot(p[0], p[2]) < 700; if (near) playerShells++; else enemyShells++; born[s] = near ? 'player' : 'enemy'; }
      if (snap0[s].a === 1 && snap1[s].a !== 1) { ends++; const p0 = snap0[s].p, v = snap0[s].v, p1 = p0.map((c, k) => c + v[k]);
        const dp = Math.hypot(p1[0], p1[1]-800, p1[2]); if (dp < 250 || Math.hypot(p0[0], p0[1]-800, p0[2]) < 250) playerHits++;
        const ta = T.tick(i-1), tb = T.tick(i); const cand = [];
        for (const [name, slots, gate] of classes) for (const sl of slots) { for (const [lab, rec] of [['t-1', ta], ['t', tb]]) { const e = T.ent(rec, sl); if (e.active !== 1) continue; for (const [pl, pp] of [['p1', p1], ['p0', p0]]) { const d3 = Math.hypot(pp[0]-e.x, pp[1]-e.y, pp[2]-e.z); const dh = Math.hypot(pp[0]-e.x, pp[2]-e.z); if (d3 < gate) cand.push({ name, sl, lab, pl, d3: Math.round(d3), dh: Math.round(dh), y: Math.round(pp[1]) }); } } }
        if (cand.length) hitsOther.push({ tick: i, slot: s, born: born[s], cand: cand.slice(0, 3) }); } } }
  console.log(`L${L} s${sd}: ticks ${n}; shells spawned enemy ${enemyShells} player-near-origin ${playerShells}; shell ends ${ends}; ends within 250 of player ${playerHits}; ends with a unit inside gate: ${hitsOther.length}`);
  for (const h of hitsOther.slice(0, 6)) console.log(`   t${h.tick} slot ${h.slot} born ${h.born}: ${JSON.stringify(h.cand)}`);
  T.close(); X.close(); }
