#!/usr/bin/env node
// Run FT-30/31 lockstep comparison across scenarios and seeds 1..5 -> out/trace/FIDELITY.md (this run's scenarios only: it is rewritten whole).
// Writes the scenario levels (95..99, T1-c 85..92, F2 83..84 & 93..94, real game levels) ONLY to out/trace/game-copy/BH2Game/ and out/trace/scenarios/, never out/wine/game/;
// game-copy is restored from backups afterwards, also on SIGINT/SIGTERM.
// Env: SCENARIO=a,b  SEEDS=1,2  TRACE_VERSION=1 (probe writes the old trace without rand callers; run dir gets a -v1 suffix)
//      BASELINES=1 appends one row per scenario x seed to out/trace/baselines.md (matched ticks, first divergence, orig state histogram).
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { dropStubs } from '../../scripts/trace/run-ours.mjs';
import { SCENARIOS, inputFor } from '../../scripts/trace/scenarios.mjs';
import { selectScenarios, writeLevelTexts } from './select.mjs';
import { buildInputBin } from './input.mjs';
import { recordOurs, levelHeader } from './ours.mjs';
import { diffTraces } from './diff.mjs';
import { stateHistogram, formatHistogram } from './metrics/states.mjs';
import { helpOnly } from '../../scripts/lib.mjs';
helpOnly(import.meta.url);

const seeds = (process.env.SEEDS ? process.env.SEEDS.split(',').map(Number) : [1, 2, 3, 4, 5]);
const only = selectScenarios(SCENARIOS, process.env.SCENARIO);
const wineDir = path.resolve('out/wine/game/BH2Game');
const copyDir = path.resolve('out/trace/game-copy/BH2Game');
const scenDir = path.resolve('out/trace/scenarios');
const traceVersion = process.env.TRACE_VERSION;
for (const name of only) if (!SCENARIOS[name]) { console.error(`unknown scenario ${name} (known: ${Object.keys(SCENARIOS).join(', ')})`); process.exit(2); }

if (!fs.existsSync(copyDir)) {
  execFileSync('node', ['tools/bh2-probe/run.mjs', '--level', '1', '--ticks', '1', '--seed', '1', '--recopy'], { stdio: 'inherit' });
}
fs.mkdirSync(scenDir, { recursive: true });
dropStubs(scenDir);   // before the links below are made: a level change must load the shipped level (L101)
for (const f of fs.readdirSync(wineDir)) {
  const dst = path.join(scenDir, f);
  if (!fs.existsSync(dst)) fs.symlinkSync(path.join(wineDir, f), dst);
}

const backups = new Map();
const restore = () => { for (const [p, buf] of backups) fs.writeFileSync(p, buf); backups.clear(); };
for (const sig of ['SIGINT', 'SIGTERM']) process.once(sig, () => { restore(); process.exit(130); });
writeLevelTexts(only, SCENARIOS, copyDir, backups);
for (const sc of only.map((n) => SCENARIOS[n])) {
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
      const inArgs = [];
      const inp = inputFor(sc, seed);
      if (inp) {
        const bp = path.join(scenDir, `${name}.bh2i`);
        fs.writeFileSync(bp, buildInputBin(inp));
        inArgs.push('--input', bp);
      }
      const runOut = execFileSync('node', [
        'tools/bh2-probe/run.mjs',
        '--level', String(sc.levelNo),
        '--ticks', String(sc.ticks),
        '--seed', String(seed),
        '--run', `lock-${name}-s${seed}${traceVersion ? `-v${traceVersion}` : ''}`,
        '--timeout', String(Math.max(120, Math.ceil(sc.ticks / 4))),
        ...inArgs,
        ...(traceVersion ? ['--trace-version', traceVersion] : []),
      ], { encoding: 'utf8', timeout: 1800000 });   // run.mjs cleans up on SIGTERM
      const ticksBin = runOut.trim().split(/\s+/)[0];
      fs.writeFileSync(path.join(path.dirname(ticksBin), 'level-header.json'), JSON.stringify(origHeader));
      const ours = await recordOurs({ level: sc.levelNo, seed, ticks: sc.ticks, assetDir: scenDir, outDir: path.dirname(ticksBin), input: inp });
      const hdrOk = origHeader.sha256 === ours.header.sha256 && origHeader.level === ours.header.level;
      if (!hdrOk) { failed = true; console.error(`LEVEL HEADER MISMATCH ${name} s${seed}: orig ${origHeader.sha256} vs ours ${ours.header.sha256}`); }
      const d = diffTraces(ticksBin, ours, sc.kind);
      const hist = stateHistogram(ticksBin, sc.kind);
      fs.writeFileSync(path.join(path.dirname(ticksBin), 'histogram.json'), JSON.stringify({ kind: sc.kind, note: 'state numbers are the original\'s (orig N)', ...hist }));
      rows.push({ name, seed, hdrOk, hist, ...d });
      console.log(`${name} seed ${seed}: matched ${d.matchedTicks}/${d.n}` + (d.firstDiv ? ` (t=${d.firstDiv.tick}: ${d.firstDiv.reason})` : '')
        + (d.matchedLanded !== d.matchedTicks ? `; ignoring hanging troopers ${d.matchedLanded}/${d.n}` + (d.firstDivLanded ? ` (t=${d.firstDivLanded.tick}: ${d.firstDivLanded.reason})` : '') : '')
        + `\n  ${formatHistogram(hist)}; max |x| ${hist.maxAbsX.toFixed(0)}, max |z| ${hist.maxAbsZ.toFixed(0)}`);
    }
  }
} finally {
  restore();
}

const md = [
  '# Lockstep Fidelity Report (`FT-30`, `FT-31`, `FT-32`)',
  '',
  '| Scenario | Seed | Matched / Total | First Divergence | Matched ignoring hanging troopers | Rand calls/tick (orig vs ours, first 10 ticks) |',
  '|---|---|---|---|---|---|',
  ...rows.map((r) => {
    const rc = r.origRand.slice(0, 10).map((o, i) => `${o.calls}/${r.oursRand[i]?.calls ?? 0}`).join(' ');
    return `| ${r.name} | ${r.seed} | ${r.matchedTicks} / ${r.n} | ${r.hdrOk ? '' : 'LEVEL HEADER MISMATCH: '}${r.firstDiv ? `t=${r.firstDiv.tick}: ${r.firstDiv.reason}` : 'exact match'} | ${r.matchedLanded !== r.matchedTicks ? `${r.matchedLanded} (t=${r.firstDivLanded.tick}: ${r.firstDivLanded.reason})` : ''} | ${rc} |`;
  }),
  '',
].join('\n');
fs.mkdirSync('out/trace', { recursive: true });
fs.writeFileSync('out/trace/FIDELITY.md', md);
if (process.env.BASELINES) {   // one row per scenario x seed x date, appended (FIDELITY.md is rewritten by every run)
  const bf = 'out/trace/baselines.md';
  const date = new Date().toISOString().slice(0, 10);
  const head = fs.existsSync(bf) ? '' : '# Lockstep baselines (T1)\nOne row per scenario x seed x run, appended by `BASELINES=1 node tools/trace/report.mjs`. State numbers are the original\'s (orig N), `t` = slot-ticks, @ = first tick.\n\n| Date | Scenario | Seed | Matched / Total | First divergence | Matched ignoring hanging troopers | Orig states reached |\n|---|---|---|---|---|---|---|\n';
  fs.appendFileSync(bf, head + rows.map((r) => `| ${date} | ${r.name} | ${r.seed} | ${r.matchedTicks} / ${r.n} | ${r.firstDiv ? `t=${r.firstDiv.tick}: ${r.firstDiv.reason.replace(/\|/g, '/')}` : 'exact match'} | ${r.matchedLanded !== r.matchedTicks ? r.matchedLanded : ''} | ${formatHistogram(r.hist)}; max abs x ${r.hist.maxAbsX.toFixed(0)}, z ${r.hist.maxAbsZ.toFixed(0)} |`).join('\n') + '\n');
}
console.log('wrote out/trace/FIDELITY.md');
if (failed) process.exit(1);
