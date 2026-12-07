#!/usr/bin/env node
// Compare-only lockstep: reuse the original traces out/trace/lock-<scenario>-s<seed>/ticks.bin, record ours, diff. No game of the original is run.
//   SCENARIO=apc1-long,apc2 SEEDS=1,2 node tools/trace/compare.mjs            first unit of the scenario (rng stream of the whole level)
//   SCENARIO=apcbox KIND=soldier node tools/trace/compare.mjs                 every soldier slot (positions + rng); soldier yaw is ignored (camera yaw in the original)
// One game at a time (ps check); scenario levels are written to out/trace/s1-scen only, never out/wine/game.
import fs from 'node:fs'; import path from 'node:path';
import { SCENARIOS, inputFor } from '../../scripts/trace/scenarios.mjs';
import { recordOurs } from './ours.mjs';
import { diffTraces } from './diff.mjs';
import { diffEnemy } from './enemy.mjs';
const seeds = process.env.SEEDS ? process.env.SEEDS.split(',').map(Number) : [1, 2, 3, 4, 5];
const wineDir = path.resolve('out/wine/game/BH2Game'), dir = path.resolve('out/trace/s1-scen');
fs.mkdirSync(dir, { recursive: true });
for (const f of fs.readdirSync(wineDir)) { const d = path.join(dir, f); if (!fs.existsSync(d)) fs.symlinkSync(path.join(wineDir, f), d); }
for (const n of (process.env.SCENARIO ?? '').split(',').filter(Boolean)) {
  const sc = SCENARIOS[n]; if (!sc) throw new Error(`unknown scenario ${n}`);
  const lp = path.join(dir, `Level_${sc.levelNo}`);
  fs.rmSync(lp, { force: true });   // it is a symlink into out/wine/game: writing through it overwrote the shipped level (L56)
  fs.writeFileSync(lp, sc.text);
  const kind = process.env.KIND ?? sc.kind;
  for (const seed of seeds) {
    const ours = await recordOurs({ level: sc.levelNo, seed, ticks: sc.ticks, assetDir: dir, input: inputFor(sc, seed) });
    const d = diffTraces(path.resolve(`out/trace/lock-${n}-s${seed}/ticks.bin`), ours, kind, { ignoreYaw: kind === 'soldier' });
    console.log(`${n}${kind !== sc.kind ? ' (' + kind + ')' : ''} s${seed}: ${d.matchedTicks}/${d.n}` + (d.firstDiv ? ` t=${d.firstDiv.tick}: ${d.firstDiv.reason}` : '') + (d.matchedLanded !== d.matchedTicks ? `; no-hang ${d.matchedLanded}` + (d.firstDivLanded ? ` t=${d.firstDivLanded.tick}: ${d.firstDivLanded.reason}` : '') : ''));
    const e = diffEnemy(path.resolve(`out/trace/lock-${n}-s${seed}/extra.bin`), ours.trace);   // SPEC-DEBUG-108: ENEMY on every tick
    console.log(`${n} s${seed} ENEMY: ${e.firstDiv ? `FAIL t=${e.firstDiv.tick}: ${e.firstDiv.reason}` : `PASS ${e.n}/${e.n} ticks`}`);
    if (e.firstDiv) process.exitCode = 1;
  }
}
