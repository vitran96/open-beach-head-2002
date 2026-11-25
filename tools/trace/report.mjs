#!/usr/bin/env node
// Run FT-30/31 lockstep comparison across scenarios and seeds 1..5 -> out/trace/FIDELITY.md
// Writes scenario Level_95..99 ONLY to out/trace/game-copy/BH2Game/ and out/trace/scenarios/, never out/wine/game/.
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { SCENARIOS } from '../../scripts/trace/scenarios.mjs';
import { recordOurs, levelHeader } from './ours.mjs';
import { diffTraces } from './diff.mjs';

const seeds = (process.env.SEEDS ? process.env.SEEDS.split(',').map(Number) : [1, 2, 3, 4, 5]);
const only = process.env.SCENARIO ? process.env.SCENARIO.split(',') : Object.keys(SCENARIOS);
const wineDir = path.resolve('out/wine/game/BH2Game');
const copyDir = path.resolve('out/trace/game-copy/BH2Game');
const scenDir = path.resolve('out/trace/scenarios');

if (!fs.existsSync(copyDir)) {
  execFileSync('node', ['tools/bh2-probe/run.mjs', '--level', '1', '--ticks', '1', '--seed', '1', '--recopy'], { stdio: 'inherit' });
}
fs.mkdirSync(scenDir, { recursive: true });
for (const f of fs.readdirSync(wineDir)) {
  const dst = path.join(scenDir, f);
  if (!fs.existsSync(dst)) fs.symlinkSync(path.join(wineDir, f), dst);
}

const backups = new Map();
for (const sc of Object.values(SCENARIOS)) {
  const cp = path.join(copyDir, `Level_${sc.levelNo}`);
  if (fs.existsSync(cp)) backups.set(cp, fs.readFileSync(cp));
  fs.writeFileSync(cp, sc.text);
  const sp = path.join(scenDir, `Level_${sc.levelNo}`);
  try { fs.unlinkSync(sp); } catch {}
  fs.writeFileSync(sp, sc.text);
}

const rows = [];
let failed = false;
try {
  for (const name of only) {
    const sc = SCENARIOS[name];
    for (const seed of seeds) {
      const origHeader = levelHeader(copyDir, sc.levelNo);   // level text the original is about to read
      const runOut = execFileSync('node', [
        'tools/bh2-probe/run.mjs',
        '--level', String(sc.levelNo),
        '--ticks', String(sc.ticks),
        '--seed', String(seed),
        '--run', `lock-${name}-s${seed}`,
      ], { encoding: 'utf8', timeout: 600000 });   // run.mjs cleans up on SIGTERM
      const ticksBin = runOut.trim().split(/\s+/)[0];
      fs.writeFileSync(path.join(path.dirname(ticksBin), 'level-header.json'), JSON.stringify(origHeader));
      const ours = await recordOurs({ level: sc.levelNo, seed, ticks: sc.ticks, assetDir: scenDir, outDir: path.dirname(ticksBin) });
      const hdrOk = origHeader.sha256 === ours.header.sha256 && origHeader.level === ours.header.level;
      if (!hdrOk) { failed = true; console.error(`LEVEL HEADER MISMATCH ${name} s${seed}: orig ${origHeader.sha256} vs ours ${ours.header.sha256}`); }
      const d = diffTraces(ticksBin, ours, sc.kind);
      rows.push({ name, seed, hdrOk, ...d });
      console.log(`${name} seed ${seed}: matched ${d.matchedTicks}/${d.n}` + (d.firstDiv ? ` (t=${d.firstDiv.tick}: ${d.firstDiv.reason})` : ''));
    }
  }
} finally {
  for (const [p, buf] of backups) fs.writeFileSync(p, buf);
}

const md = [
  '# Lockstep Fidelity Report (`FT-30`, `FT-31`, `FT-32`)',
  '',
  '| Scenario | Seed | Matched / Total | First Divergence | Rand calls/tick (orig vs ours, first 10 ticks) |',
  '|---|---|---|---|---|',
  ...rows.map((r) => {
    const rc = r.origRand.slice(0, 10).map((o, i) => `${o.calls}/${r.oursRand[i]?.calls ?? 0}`).join(' ');
    return `| ${r.name} | ${r.seed} | ${r.matchedTicks} / ${r.n} | ${r.hdrOk ? '' : 'LEVEL HEADER MISMATCH: '}${r.firstDiv ? `t=${r.firstDiv.tick}: ${r.firstDiv.reason}` : 'exact match'} | ${rc} |`;
  }),
  '',
].join('\n');
fs.mkdirSync('out/trace', { recursive: true });
fs.writeFileSync('out/trace/FIDELITY.md', md);
console.log('wrote out/trace/FIDELITY.md');
if (failed) process.exit(1);
