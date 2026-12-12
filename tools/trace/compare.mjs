#!/usr/bin/env node
// Compare-only lockstep: reuse the original traces out/trace/lock-<scenario>-s<seed>/ticks.bin, record ours, diff. No game of the original is run.
//   SCENARIO=apc1-long,apc2 SEEDS=1,2 node tools/trace/compare.mjs            first unit of the scenario (rng stream of the whole level)
//   SCENARIO=apcbox KIND=soldier node tools/trace/compare.mjs                 every soldier slot (positions + rng); soldier yaw is ignored (camera yaw in the original)
// One game at a time (ps check); scenario levels are written to out/trace/s1-scen only, never out/wine/game.
//   OURS_JSON=<ours.json> SCENARIO=tank-shot SEEDS=1 node tools/trace/compare.mjs   use a recorded ours trace instead of the game (tests; one scenario, one seed)
//   WRECK=1 node tools/trace/compare.mjs                                      L32 s2 wreck hit (t1638) via p9/ai19.mjs, which owns that check
import fs from 'node:fs'; import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { SCENARIOS, inputFor } from '../../scripts/trace/scenarios.mjs';
import { recordOurs } from './ours.mjs';
import { diffTraces } from './diff.mjs';
import { diffEnemy } from './enemy.mjs';
import { slotsOfKind } from './layout.mjs';
import { open } from './p9/lib.mjs';
import { randPerTick } from './metrics/rand.mjs';
import { helpOnly } from '../../scripts/lib.mjs';
helpOnly(import.meta.url);
// SPEC-DEBUG-106 tank_turret key: active turret slots (0x31..0x3C) per tick, orig vs ours. Ours has no turret entity yet (the blown
// turret is a debris object, events.c TU[], not in the ctl state), so a missing ours turret shows as a divergence at its first tick.
function diffTurret(origTicks, oursTrace) {
  const T = open(origTicks), slots = slotsOfKind('tank_turret');
  try {
    const oursAny = oursTrace.some((r) => (r.entities ?? []).some((e) => e.kind === 'tank_turret'));
    for (let t = 0; t < Math.min(T.n, oursTrace.length); t++) {
      const rec = T.tick(t);
      const orig = slots.filter((s) => T.ent(rec, s).active === 1);
      const ours = (oursTrace[t].entities ?? []).filter((e) => e.kind === 'tank_turret' && e.active).map((e) => e.slot).sort((a, b) => a - b);
      if (orig.join() !== ours.join()) {
        const hex = (a) => `[${a.map((s) => '0x' + s.toString(16)).join(',')}]`;
        return { n: T.n, firstDiv: { tick: t, reason: `tank_turret active slots: orig ${hex(orig)}, ours ${hex(ours)}` + (oursAny ? '' : ' (ours reports no tank_turret entity)') } };
      }
      // SPEC-DEBUG-117: position of each detached (parent -1) turret, x y z within 1 unit
      for (const s of orig) {
        const o = T.ent(rec, s);
        if (o.parent !== -1) continue;
        const u = oursTrace[t].entities.find((e) => e.kind === 'tank_turret' && e.slot === s);
        for (const [i, ax] of ['x', 'y', 'z'].entries()) if (Math.abs(o[ax] - u.pos[i]) > 1) return { n: T.n, firstDiv: { tick: t, reason: `tank_turret 0x${s.toString(16)} ${ax}: orig ${o[ax].toFixed(2)}, ours ${u.pos[i].toFixed(2)}` } };
      }
    }
    return { n: T.n, firstDiv: null };
  } finally { T.close(); }
}
const seeds = process.env.SEEDS ? process.env.SEEDS.split(',').map(Number) : [1, 2, 3, 4, 5];
const wineDir = path.resolve('out/wine/game/BH2Game'), dir = path.resolve('out/trace/s1-scen');
fs.mkdirSync(dir, { recursive: true });
// stale scenario stubs (regular Level_NN files from an earlier run) must go: a level change (tank-shot L81 -> L82) would load them instead of the shipped level
for (const f of fs.readdirSync(dir)) if (/^Level_\d+$/.test(f) && !fs.lstatSync(path.join(dir, f)).isSymbolicLink()) fs.rmSync(path.join(dir, f));
for (const f of fs.readdirSync(wineDir)) { const d = path.join(dir, f); if (!fs.existsSync(d)) fs.symlinkSync(path.join(wineDir, f), d); }
for (const n of (process.env.SCENARIO ?? '').split(',').filter(Boolean)) {
  const sc = SCENARIOS[n]; if (!sc) throw new Error(`unknown scenario ${n}`);
  const lp = path.join(dir, `Level_${sc.levelNo}`);
  fs.rmSync(lp, { force: true });   // it is a symlink into out/wine/game: writing through it overwrote the shipped level (L56)
  fs.writeFileSync(lp, sc.text);
  const kind = process.env.KIND ?? sc.kind;
  for (const seed of seeds) {
    let ours;
    if (process.env.OURS_JSON) { if (seeds.length > 1) throw new Error('OURS_JSON needs exactly one seed'); const j = JSON.parse(fs.readFileSync(process.env.OURS_JSON, 'utf8')); ours = { ...j, rand: randPerTick(j.trace.map((x) => x.rng)) }; }
    else ours = await recordOurs({ level: sc.levelNo, seed, ticks: sc.ticks, assetDir: dir, input: inputFor(sc, seed) });
    const d = diffTraces(path.resolve(`out/trace/lock-${n}-s${seed}/ticks.bin`), ours, kind, { ignoreYaw: kind === 'soldier' });
    console.log(`${n}${kind !== sc.kind ? ' (' + kind + ')' : ''} s${seed}: ${d.matchedTicks}/${d.n}` + (d.firstDiv ? ` t=${d.firstDiv.tick}: ${d.firstDiv.reason}` : '') + (d.matchedLanded !== d.matchedTicks ? `; no-hang ${d.matchedLanded}` + (d.firstDivLanded ? ` t=${d.firstDivLanded.tick}: ${d.firstDivLanded.reason}` : '') : ''));
    const e = diffEnemy(path.resolve(`out/trace/lock-${n}-s${seed}/extra.bin`), ours.trace);   // SPEC-DEBUG-108: ENEMY on every tick
    console.log(`${n} s${seed} ENEMY: ${e.firstDiv ? `FAIL t=${e.firstDiv.tick}: ${e.firstDiv.reason}` : `PASS ${e.n}/${e.n} ticks`}`);
    if (e.firstDiv) process.exitCode = 1;
    if (n === 'tank-shot') {   // SPEC-DEBUG-106: the blow-off turret leaves at t294 in the original
      const tt = diffTurret(path.resolve(`out/trace/lock-${n}-s${seed}/ticks.bin`), ours.trace);
      console.log(`${n} s${seed} tank_turret: ${tt.firstDiv ? `FAIL t=${tt.firstDiv.tick}: ${tt.firstDiv.reason}` : `PASS ${tt.n}/${tt.n} ticks`}`);
      if (tt.firstDiv) process.exitCode = 1;
    }
  }
}
if (process.env.WRECK) {   // SPEC-DEBUG-106 wreck key: shell stopped by the wreck on L32 s2 (t1638), ai19 row
  const r = spawnSync(process.execPath, ['tools/trace/p9/ai19.mjs'], { encoding: 'utf8' });
  const row = (r.stdout.split('\n').find((l) => l.startsWith('wreck stops shell')) ?? '').split('|').map((s) => s.trim());
  const ok = row.length === 5 && row[4] === 'PASS';
  console.log(`wreck L32 s2 t1638: ${row.length === 5 ? `ours ${row[1]}, orig ${row[2]}, ${row[4]}` : 'FAIL no wreck row from ai19 ' + r.stderr}`);
  if (!ok) process.exitCode = 1;
}
