#!/usr/bin/env node
// Batch level comparison: reuse or run bh2-probe (out/trace/lvl-<N>-s<S>/ticks.bin) + recordOurs + diffProperties -> spec/analysis/trace-levels.md.
// CLI: node tools/trace/levels.mjs [--all] [--levels 1,2,22] [--seeds 1,2,3] [--ticks 3000] [--jobs N] [--out spec/analysis/trace-levels.md]
import { execFileSync, spawn } from 'node:child_process';
import { closeSync, existsSync, fstatSync, lstatSync, mkdirSync, openSync, readdirSync, readSync, symlinkSync, unlinkSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseTrace } from './decode.mjs';
import { diffProperties } from './diff.mjs';
import { TRACE_HEADER_SIZE } from './layout.mjs';
import { recordOurs } from './ours.mjs';

// One representative per LVL-01..19 group + LVL-24 overrun (spec/fidelity/scorecard.tsv).
export const DEFAULT_LEVELS = [1, 2, 3, 4, 11, 12, 13, 22, 24, 25, 32, 36, 40, 51, 55, 66, 70, 81, 85, 95];
export const DEFAULT_SEEDS = [1, 2, 3];
export const DEFAULT_TICKS = 3000;
export const DEFAULT_OUT = 'spec/analysis/trace-levels.md';

const assetsDir = path.resolve('out/assets/BH2Game');
const wineDir = path.resolve('out/wine/game/BH2Game');
const assetStageDir = path.resolve('out/trace/lvl-assets');

// Stage symlinks so ours.mjs (which reads Level_${level} without zero-padding) and obh (Level_%02d) see identical shipped files without touching out/wine/game.
export function ensureAssetDir(srcDir = existsSync(assetsDir) ? assetsDir : wineDir, dstDir = assetStageDir) {
  mkdirSync(dstDir, { recursive: true });
  const link = (dst, target) => {
    try { if (lstatSync(dst).isSymbolicLink()) unlinkSync(dst); } catch {}
    if (!existsSync(dst)) symlinkSync(target, dst);
  };
  for (const f of readdirSync(srcDir)) link(path.join(dstDir, f), path.join(srcDir, f));
  for (let n = 1; n <= 9; n++) {
    const target = path.join(srcDir, `Level_0${n}`);
    if (existsSync(target)) link(path.join(dstDir, `Level_${n}`), target);
  }
  return dstDir;
}

const rleSpawns = (arr) => {
  if (!arr.length) return '-';
  const out = [];
  for (let i = 0; i < arr.length; ) {
    let j = i + 1;
    while (j < arr.length && arr[j] === arr[i]) j++;
    out.push(j - i > 1 ? `${arr[i]}x${j - i}` : `${arr[i]}`);
    i = j;
  }
  return out.join(',');
};

const mdSafe = (s) => String(s).replace(/\|/g, '/');

export function summarizeLevel(level, seedRuns) {
  const ticksList = [...new Set(seedRuns.map((r) => r.diff.n))];
  const ticks = ticksList.length === 1 ? String(ticksList[0]) : seedRuns.map((r) => `s${r.seed}:${r.diff.n}`).join(', ');
  const enemies = [...new Set(seedRuns.map((r) => r.enemyTotal).filter((v) => v !== null && v !== undefined))];
  const enemy = enemies.length ? enemies.join(', ') : '-';

  const spotVals = seedRuns.map((r) => ({ seed: r.seed, sp: r.diff.flags?.spotlight })).filter((x) => x.sp);
  let spotlight = '-';
  if (spotVals.length) {
    const bad = spotVals.find((x) => !x.sp.match);
    if (bad) spotlight = `DIFF s${bad.seed}: orig ${bad.sp.orig}, ours ${bad.sp.ours}`;
    else {
      const vals = [...new Set(spotVals.map((x) => x.sp.ours))];
      spotlight = vals.length === 1 ? `${vals[0]} (match)` : 'match';
    }
  }

  const kinds = [];
  for (const r of seedRuns) for (const k of Object.keys(r.diff.kinds)) if (!kinds.includes(k)) kinds.push(k);

  const countParts = [];
  const spawnParts = [];
  const spawnDiffs = [];
  for (const k of kinds) {
    const perSeed = seedRuns.map((r) => ({ seed: r.seed, d: r.diff.kinds[k] })).filter((x) => x.d);
    const pairs = [...new Set(perSeed.map((x) => `${x.d.origCount}/${x.d.oursCount}`))];
    countParts.push(pairs.length === 1 ? `${k} ${pairs[0]}` : `${k} ${perSeed.map((x) => `s${x.seed}:${x.d.origCount}/${x.d.oursCount}`).join(' ')}`);

    let kDiff = null;
    for (const { seed, d } of perSeed) {
      if (d.origCount !== d.oursCount) { kDiff = `s${seed} ${k} count ${d.origCount}/${d.oursCount}`; break; }
      const idx = d.origSpawns.findIndex((t, i) => d.oursSpawns[i] !== t);
      if (idx >= 0) { kDiff = `s${seed} ${k}#${idx} ${d.origSpawns[idx]} vs ${d.oursSpawns[idx]}`; break; }
    }
    if (kDiff) spawnDiffs.push(kDiff);
    else {
      const sigs = [...new Set(perSeed.map((x) => rleSpawns(x.d.origSpawns)))];
      spawnParts.push(sigs.length === 1 ? `${k} ${sigs[0]}` : `${k} ${perSeed.map((x) => `s${x.seed}:${rleSpawns(x.d.origSpawns)}`).join(' ')}`);
    }
  }

  const counts = countParts.length ? countParts.join('; ') : '-';
  const spawns = spawnDiffs.length ? `DIFF: ${spawnDiffs.join('; ')}` : (spawnParts.length ? `match (${spawnParts.join('; ')})` : '-');

  const stateDiffs = [];
  for (const r of seedRuns) {
    const first = r.diff.diffs.find((d) => d.includes(' state '));
    if (first) stateDiffs.push(`s${r.seed}: ${first}`);
  }
  const states = stateDiffs.length ? stateDiffs.join('; ') : 'match';
  // SPEC-DEBUG-105: first position / heading difference per seed (includes "not measured"), else match. Soldier heading is skipped in diffProperties (LVL-26).
  const poseCol = (tag) => {
    const hits = seedRuns.map((r) => { const d = r.diff.diffs.find((x) => x.includes(tag)); return d ? `s${r.seed}: ${d}` : null; }).filter(Boolean);
    return hits.length ? hits.join('; ') : 'match';
  };

  return {
    level,
    seeds: seedRuns.map((r) => r.seed).join(','),
    ticks,
    enemy,
    spotlight,
    counts: mdSafe(counts),
    spawns: mdSafe(spawns),
    position: mdSafe(poseCol(' spawn position')),
    heading: mdSafe(poseCol(' spawn heading')),
    states: mdSafe(states),
    ok: seedRuns.every((r) => r.diff.ok),
  };
}

// SPEC-DEBUG-105 allowlist from out/trace/levels-t3.md (W2-T3).
const CRATE_POS_LEVELS = [
  6, 9, 12, 13, 14, 15, 17, 18, 19, 21, 23, 24, 25, 30, 31, 32, 33, 34, 35, 36,
  37, 38, 39, 41, 42, 43, 44, 45, 47, 48, 50, 51, 52, 53, 54, 55, 58, 59, 60,
  62, 63, 64, 65, 67, 68, 69, 70, 71, 72, 73, 75, 77, 78, 79, 80, 81, 82, 83,
  84, 85, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99,
];
export const DIFF_ALLOWLIST = {
  ...Object.fromEntries(CRATE_POS_LEVELS.map((l) => [l, ['position']])),
  61: ['spawns'],
  76: ['spawns', 'position'],
  86: ['spawns', 'position'],
  87: ['spawns', 'position'],
  88: ['spawns', 'position', 'states'],
};

const DIFF_FIELDS = [
  ['spotlight', (r) => r.spotlight.startsWith('DIFF')],
  ['spawns', (r) => r.spawns.startsWith('DIFF:')],
  ['position', (r) => r.position !== 'match'],
  ['heading', (r) => r.heading !== 'match'],
  ['states', (r) => r.states !== 'match'],
];

export function checkAllowlist(rows, allowlist = DIFF_ALLOWLIST) {
  const failures = [];
  for (const row of rows) {
    const allowed = new Set(allowlist[row.level] ?? []);
    const actual = DIFF_FIELDS.filter(([, pred]) => pred(row)).map(([name]) => name);
    for (const f of actual) {
      if (!allowed.has(f)) failures.push(`level ${row.level}: unallowlisted ${f} diff`);
    }
    for (const f of allowed) {
      if (!actual.includes(f)) failures.push(`level ${row.level}: stale allowlist entry for ${f}`);
    }
  }
  return failures;
}

export function formatLevelsReport(rows, opts = {}) {
  const ticks = opts.ticks ?? DEFAULT_TICKS;
  const seeds = opts.seeds ?? DEFAULT_SEEDS;
  const lines = [
    '# Level Batch Property Comparison (`T1`)',
    '',
    `- Tool: \`node tools/trace/levels.mjs\` (reuses \`out/trace/lvl-<N>-s<S>/ticks.bin\` when present, else runs \`tools/bh2-probe/run.mjs\`, \`recordOurs\`, and \`diffProperties\`)`,
    `- Seeds: \`${seeds.join(', ')}\`; target ticks: \`${ticks}\``,
    '',
    '| Level | Seeds | Ticks | ENEMY (t1) | Spotlight | Counts (orig/ours) | Spawn ticks | Position (x,z) | Heading | Mapped state sequence |',
    '|---|---|---|---|---|---|---|---|---|---|',
    ...rows.map((r) => `| ${r.level} | ${r.seeds} | ${r.ticks} | ${r.enemy} | ${r.spotlight} | ${r.counts} | ${r.spawns} | ${r.position} | ${r.heading} | ${r.states} |`),
    '',
  ];
  return lines.join('\n');
}

export function parseArgs(argv) {
  const opt = (n) => { const i = argv.indexOf(`--${n}`); return i >= 0 ? argv[i + 1] : undefined; };
  const numList = (s) => s.split(',').map((x) => x.trim()).filter(Boolean).map(Number);
  const all = argv.includes('--all');
  const lvArg = opt('levels') ?? opt('level');
  const levels = all ? Array.from({ length: 99 }, (_, i) => i + 1) : lvArg ? numList(lvArg) : DEFAULT_LEVELS;
  const seedsArg = opt('seeds');
  const seeds = seedsArg ? numList(seedsArg) : DEFAULT_SEEDS;
  const ticks = Number(opt('ticks') ?? DEFAULT_TICKS);
  const jobsArg = opt('jobs');
  const jobs = jobsArg !== undefined ? Number(jobsArg) : 1;
  const out = opt('out') ?? DEFAULT_OUT;
  if (!levels.length || levels.some((n) => !Number.isInteger(n) || n < 1 || n > 99)) throw new Error(`invalid levels: ${lvArg}`);
  if (!seeds.length || seeds.some((s) => !Number.isInteger(s) || s < 0)) throw new Error(`invalid seeds: ${seedsArg}`);
  if (!Number.isInteger(ticks) || ticks < 2) throw new Error(`invalid ticks: ${ticks}`);
  if (!Number.isInteger(jobs) || jobs < 1) throw new Error(`invalid jobs: ${jobsArg}`);
  return { levels, seeds, ticks, jobs, out };
}

function defaultProbeRunner({ level, seed, ticks, runName, timeout, slot, noBuild }) {
  const args = [
    'tools/bh2-probe/run.mjs',
    '--level', String(level),
    '--seed', String(seed),
    '--ticks', String(ticks),
    '--run', runName,
    '--timeout', String(timeout),
    ...(slot !== undefined ? ['--slot', String(slot)] : []),
    ...(noBuild ? ['--no-build'] : []),
  ];
  return new Promise((res, rej) => {
    const p = spawn(process.execPath, args, { stdio: 'inherit' });
    p.on('error', rej);
    p.on('exit', (code) => (code === 0 ? res() : rej(new Error(`bh2-probe exited ${code} for ${runName}`))));
  });
}

export async function runLevelBatch(opts) {
  const { levels, seeds, ticks, out } = opts;
  const jobs = opts.jobs ?? 1;
  const outRoot = path.resolve(opts.outRoot ?? 'out/trace');
  const assetDir = opts.assetDir ?? ensureAssetDir();
  const runProbe = opts.probeRunner ?? defaultProbeRunner;
  const oursRecorder = opts.oursRecorder ?? recordOurs;

  const tasks = [];
  const perLevel = levels.map(() => new Array(seeds.length));
  const doneCount = new Array(levels.length).fill(0);
  let needBuild = false;
  for (let li = 0; li < levels.length; li++) {
    for (let si = 0; si < seeds.length; si++) {
      const level = levels[li], seed = seeds[si];
      const runName = `lvl-${level}-s${seed}`;
      const ticksBin = path.join(outRoot, runName, 'ticks.bin');
      if (!existsSync(ticksBin)) needBuild = true;
      tasks.push({ li, si, level, seed, runName, ticksBin });
    }
  }
  if (jobs > 1 && needBuild && !opts.probeRunner) {
    execFileSync(process.execPath, ['tools/bh2-probe/build.mjs'], { stdio: 'inherit' });
  }

  const rowsByLevel = new Array(levels.length);
  const writeProgress = () => {
    if (!out) return;
    const ready = rowsByLevel.filter(Boolean);
    if (!ready.length) return;
    mkdirSync(path.dirname(out), { recursive: true });
    writeFileSync(out, formatLevelsReport(ready, { ticks, seeds }));
  };

  let next = 0;
  const workerCount = Math.min(jobs, tasks.length);
  const worker = async (slot) => {
    while (next < tasks.length) {
      const t = tasks[next++];
      if (!existsSync(t.ticksBin)) {
        await runProbe({
          level: t.level,
          seed: t.seed,
          ticks,
          runName: t.runName,
          timeout: Math.max(120, Math.ceil(ticks / 4)),
          slot: jobs > 1 ? slot : undefined,
          noBuild: jobs > 1,
        });
      }
      const fd = openSync(t.ticksBin, 'r');
      let origTicks = ticks;
      try {
        const head = Buffer.alloc(TRACE_HEADER_SIZE);
        readSync(fd, head, 0, TRACE_HEADER_SIZE, 0);
        origTicks = parseTrace(head, fstatSync(fd).size).tickCount;
      } finally { closeSync(fd); }
      const runTicks = Math.min(ticks, origTicks);
      const ours = await oursRecorder({ level: t.level, seed: t.seed, ticks: runTicks, assetDir, outDir: path.dirname(t.ticksBin) });
      const diff = diffProperties(t.ticksBin, ours);
      perLevel[t.li][t.si] = { seed: t.seed, enemyTotal: ours.header?.t1?.enemy_total ?? null, diff };
      console.log(`level ${t.level} s${t.seed}: n=${diff.n} enemy=${ours.header?.t1?.enemy_total} ok=${diff.ok}${diff.diffs.length ? ' -> ' + diff.diffs[0] : ''}`);
      if (++doneCount[t.li] === seeds.length) {
        rowsByLevel[t.li] = summarizeLevel(t.level, perLevel[t.li]);
        writeProgress();
      }
    }
  };
  await Promise.all(Array.from({ length: workerCount }, (_, i) => worker(i + 1)));
  return rowsByLevel;
}

if (process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1]) {
  const opts = parseArgs(process.argv.slice(2));
  const rows = await runLevelBatch(opts);
  console.log(`wrote ${opts.out} (${rows.length} levels)`);
  const failures = checkAllowlist(rows);
  if (failures.length) {
    for (const f of failures) console.error(`FAIL: ${f}`);
    process.exitCode = 1;
  }
}
