// AI-05 check: tank/APC avoidance state (0xC / 0x11) across lock-tank-apc-s1..5 traces.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import { open, slotsOfKind } from './lib.mjs';
const rad = Math.PI/180;
const tanks = slotsOfKind('tank'), apcs = [...slotsOfKind('apc1'),...slotsOfKind('apc2'),...slotsOfKind('apc3')];
for (const s of [1,2,3,4,5]) {
  const T = open(`out/trace/lock-tank-apc-s${s}/ticks.bin`);
  let prev = null; const out = []; let both = 0, minSq = 1e9, minSqT = -1, state12 = 0, state17 = 0, bothClose=0;
  for (let i = 0; i < T.n; i++) {
    const r = T.tick(i);
    const U = [];
    for (const sl of tanks) { const e = T.ent(r, sl); if (e.active === 1) U.push({ k: 'tank', sl, ...e, st: T.st(r, sl).state }); }
    for (const sl of apcs) { const e = T.ent(r, sl); if (e.active === 1) U.push({ k: 'apc', sl, ...e, st: T.st(r, sl).state }); }
    const t = U.filter(u => u.k === 'tank'), a = U.filter(u => u.k === 'apc');
    if (t.length && a.length) { both++; const dx = Math.abs(t[0].x - a[0].x), dz = Math.abs(t[0].z - a[0].z); const m = Math.max(dx, dz); if (m < minSq) { minSq = m; minSqT = r.readUInt32LE(0); } if (dx < 1500 && dz < 1500) bothClose++; }
    for (const u of U) { let ps = prev?.find(p => p.sl === u.sl); const av = u.k === 'tank' ? 12 : 17;
      if (u.st === av) { if (u.k==='tank') state12++; else state17++; }
      if (ps && u.st === av && ps.st !== av) {
        // candidate check on previous record (start-of-tick pos)
        const others = U.filter(p => p.sl !== u.sl);
        const hx = -Math.sin(u.yaw*rad), hz = -Math.cos(u.yaw*rad); const ps2 = ps; ps = u;
        const c = others.map(o => { const dx = o.x - ps.x, dz = o.z - ps.z, d = Math.hypot(dx, dz) || 1; return `${o.k}@${o.sl}: dx ${dx.toFixed(0)} dz ${dz.toFixed(0)} dot ${((hx*dx+hz*dz)/d).toFixed(3)} sq<1500=${Math.abs(dx)<1500&&Math.abs(dz)<1500}`; });
        const pts = [[200,200],[200,-200],[-200,200],[-200,-200]].map(([px,pz]) => { const dx = px-ps.x, dz = pz-ps.z, d = Math.hypot(dx,dz)||1; return {sq: Math.abs(dx)<1500&&Math.abs(dz)<1500, dot:(hx*dx+hz*dz)/d}; }).filter(p=>p.sq&&p.dot>0.9).length;
        out.push(`  t${r.readUInt32LE(0)} ${u.k}@${u.sl} -> avoid state ${av} (prev state ${ps.st}) at (${ps.x.toFixed(0)},${ps.z.toFixed(0)}); others: ${c.join(' | ')||'none'}; points matching(>0.9): ${pts}`);
      } }
    prev = U;
  }
  console.log(`s${s}: ticks ${T.n}; ticks with tank&apc both active ${both}; both within 1500 square ${bothClose}; min square dist ${minSq.toFixed(0)} @t${minSqT}; tank-in-0xC ticks ${state12}, apc-in-0x11 ticks ${state17}`);
  out.forEach(l => console.log(l)); T.close();
}
