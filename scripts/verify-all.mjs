#!/usr/bin/env node
// One command for the whole verification check (Wave V0, PLAN-FIDELITY-3.md). Node built-ins only.
// Usage: node scripts/verify-all.mjs [--quick] [--only <step>]
import { spawnSync } from 'node:child_process';
import { readFileSync, readdirSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const LEVEL_LIST = '1,2,3,4,11,12,13,22,24,25,32,36,40,51,55,66,70,79,81,85,95';
export const STEP_NAMES = ['build', 'ctest', 'play', 'trace', 'no-assets', 'score', 'lockstep', 'levels'];

export function parseArgs(argv) {
  let quick = false;
  let only = null;
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--quick') quick = true;
    else if (a === '--only') {
      only = argv[++i];
      if (!only) throw new Error('--only requires a step name');
    } else if (a.startsWith('--only=')) {
      only = a.slice('--only='.length);
    } else {
      throw new Error(`unknown argument: ${a}`);
    }
  }
  const onlyList = only ? only.split(',').map((s) => s.trim()).filter(Boolean) : null;
  if (onlyList) {
    if (!onlyList.length) throw new Error('--only requires at least one step');
    for (const s of onlyList) {
      if (!STEP_NAMES.includes(s)) throw new Error(`unknown step "${s}" (valid: ${STEP_NAMES.join(', ')})`);
    }
  }
  return { quick, only: onlyList };
}

export function parseBaselines(text) {
  const rows = [];
  for (const raw of text.split('\n')) {
    const line = raw.trim();
    if (!line || line.startsWith('#')) continue;
    const cols = line.split('\t').map((s) => s.trim());
    if (cols[0] === 'scenario') continue;
    if (cols.length < 4) throw new Error(`bad baseline row: ${raw}`);
    const [scenario, kind, seedStr, ticksStr] = cols;
    const seed = Number(seedStr);
    const matchedTicks = Number(ticksStr);
    if (!scenario || !kind || !Number.isInteger(seed) || !Number.isInteger(matchedTicks) || matchedTicks < 0) {
      throw new Error(`invalid baseline values: ${raw}`);
    }
    rows.push({ scenario, kind, seed, matchedTicks });
  }
  return rows;
}

// Parse one line of tools/trace/compare.mjs stdout:
// "<scenario>[ (<kind>)] s<seed>: <matched>/<n>[ t=...][; no-hang <matchedLanded>[ t=...]]"
export function parseCompareLine(line) {
  const m = line.match(/^(\S+)(?: \(([^)]+)\))? s(\d+): (\d+)\/(\d+)(?:.*?; no-hang (\d+))?/);
  if (!m) return null;
  const matchedTicks = Number(m[4]);
  const matchedLanded = m[6] !== undefined ? Number(m[6]) : matchedTicks;
  return {
    scenario: m[1],
    kind: m[2] ?? 'default',
    seed: Number(m[3]),
    matchedTicks,
    totalTicks: Number(m[5]),
    matchedLanded,
  };
}

export function compareLockstep(baselines, parsedLines) {
  const byKey = new Map();
  for (const r of parsedLines) {
    // Store under both explicit kind and 'default' if compare.mjs omitted "(kind)" when KIND === sc.kind.
    byKey.set(`${r.scenario}\0${r.kind}\0${r.seed}`, r);
  }
  const regressions = [];
  const gains = [];
  for (const b of baselines) {
    const lookupKind = b.kind === 'no-hang' ? 'default' : b.kind;
    const hit = byKey.get(`${b.scenario}\0${lookupKind}\0${b.seed}`)
      ?? (b.kind !== 'default' && b.kind !== 'no-hang' ? byKey.get(`${b.scenario}\0default\0${b.seed}`) : undefined);
    if (!hit) {
      regressions.push({ ...b, actual: null, reason: 'missing output' });
      continue;
    }
    const actual = b.kind === 'no-hang' ? hit.matchedLanded : hit.matchedTicks;
    if (actual < b.matchedTicks) regressions.push({ ...b, actual, reason: `${actual} < ${b.matchedTicks}` });
    else if (actual > b.matchedTicks) gains.push({ ...b, actual });
  }
  return { ok: regressions.length === 0, total: baselines.length, regressions, gains };
}

export function summarizeLevelsReport(md) {
  const rows = md.split('\n').filter((l) => l.startsWith('| ') && !l.startsWith('| Level ') && !l.startsWith('|---'));
  let countsOk = 0, spawnsOk = 0, statesOk = 0;
  for (const row of rows) {
    const cols = row.split('|').slice(1, -1).map((s) => s.trim());
    if (cols.length < 8) continue;
    const [, , , , , counts, spawns, states] = cols;
    const pairs = [...counts.matchAll(/(\d+)\/(\d+)/g)];
    if (pairs.length > 0 && pairs.every((p) => p[1] === p[2])) countsOk++;
    if (spawns.startsWith('match') || spawns === '-') spawnsOk++;
    if (states === 'match') statesOk++;
  }
  return { total: rows.length, countsOk, spawnsOk, statesOk };
}

function killLeftovers() {
  if (process.env.VERIFY_NO_KILL) return;   // a Wine lane runs beside this one: do not kill its processes
  const ps = spawnSync('ps', ['-eo', 'pid=,args='], { encoding: 'utf8' });
  if (ps.status !== 0 || !ps.stdout) return;
  for (const line of ps.stdout.split('\n')) {
    const m = line.trim().match(/^(\d+)\s+(.+)$/);
    if (!m) continue;
    const pid = Number(m[1]);
    const args = m[2];
    if (pid === process.pid || pid === process.ppid) continue;
    if (/(?:^|\s|\/)out\/build\/obh(?:\s|$)|\bwine(?:64)?\b|BH2\.exe/i.test(args)) {
      try { process.kill(pid, 'SIGKILL'); } catch {}
    }
  }
}

function runCmd(cmd, args, envExtra = {}) {
  const t0 = Date.now();
  const r = spawnSync(cmd, args, {
    cwd: root,
    env: { ...process.env, ...envExtra },
    encoding: 'utf8',
    maxBuffer: 32 * 1024 * 1024,
  });
  const secs = (Date.now() - t0) / 1000;
  if (r.stdout) process.stdout.write(r.stdout);
  if (r.stderr) process.stderr.write(r.stderr);
  return { ok: !r.error && r.status === 0, status: r.status ?? 1, stdout: r.stdout ?? '', stderr: r.stderr ?? '', secs, error: r.error };
}

function parseNodeTestSummary(out) {
  const t = out.match(/tests\s+(\d+)/)?.[1];
  const p = out.match(/pass\s+(\d+)/)?.[1];
  const f = out.match(/fail\s+(\d+)/)?.[1];
  return t && p ? `${p}/${t} passed${f && f !== '0' ? ` (${f} failed)` : ''}` : null;
}

function runLockstep() {
  const t0 = Date.now();
  const baselines = parseBaselines(readFileSync(path.join(root, 'spec/fidelity/lockstep-baselines.tsv'), 'utf8'));
  const groups = new Map();
  for (const b of baselines) {
    const envKind = b.kind === 'default' || b.kind === 'no-hang' ? '' : b.kind;
    const gk = `${b.scenario}\0${envKind}`;
    if (!groups.has(gk)) groups.set(gk, { scenario: b.scenario, envKind, seeds: new Set() });
    groups.get(gk).seeds.add(b.seed);
  }
  const parsed = [];
  let cmdFailed = false;
  for (const g of groups.values()) {
    const env = { SCENARIO: g.scenario, SEEDS: [...g.seeds].join(',') };
    if (g.envKind) env.KIND = g.envKind;
    const r = runCmd(process.execPath, ['tools/trace/compare.mjs'], env);
    if (!r.ok) cmdFailed = true;
    for (const line of r.stdout.split('\n')) {
      const p = parseCompareLine(line.trim());
      if (p) parsed.push(p);
    }
  }
  const res = compareLockstep(baselines, parsed);
  const secs = (Date.now() - t0) / 1000;
  const ok = !cmdFailed && res.ok;
  const summary = `${res.total - res.regressions.length}/${res.total} ok (${res.regressions.length} reg, ${res.gains.length} gains)`;
  return { ok, secs, summary, details: res };
}

function main() {
  let opts;
  try {
    opts = parseArgs(process.argv.slice(2));
  } catch (e) {
    console.error(`verify-all: ${e.message}`);
    process.exit(2);
  }
  const traceTests = readdirSync(path.join(root, 'tools/trace'))
    .filter((f) => f.endsWith('.test.mjs'))
    .sort()
    .map((f) => `tools/trace/${f}`);

  const selected = new Set(opts.only ?? STEP_NAMES.filter((s) => !(opts.quick && (s === 'lockstep' || s === 'levels'))));
  const results = [];
  let lockDetails = null;

  killLeftovers();
  try {
    for (const step of STEP_NAMES) {
      if (!selected.has(step)) continue;
      console.log(`\n=== [${step}] ===`);
      if (step === 'build') {
        const r = runCmd(process.execPath, ['scripts/build.mjs']);
        results.push({ step, ok: r.ok, secs: r.secs, summary: r.ok ? 'built' : `exit ${r.status}` });
      } else if (step === 'ctest') {
        const r = runCmd('nix', ['develop', '--offline', '-c', 'ctest', '--test-dir', 'out/build', '--output-on-failure']);
        const m = r.stdout.match(/(\d+)% tests passed out of (\d+)/);
        const passed = r.stdout.match(/^\s*\d+\/\d+\s+Test\s+#\d+:.*Passed/gm)?.length;
        const summary = m ? `${passed ?? (m[1] === '100' ? m[2] : '?')}/${m[2]} passed` : `exit ${r.status}`;
        results.push({ step, ok: r.ok, secs: r.secs, summary });
      } else if (step === 'play') {
        const r = runCmd(process.execPath, ['--test', '--test-concurrency=1', 'tests/play/']);
        results.push({ step, ok: r.ok, secs: r.secs, summary: parseNodeTestSummary(r.stdout) ?? `exit ${r.status}` });
      } else if (step === 'trace') {
        const r = runCmd(process.execPath, ['--test', ...traceTests, 'scripts/fidelity-score.test.mjs']);
        results.push({ step, ok: r.ok, secs: r.secs, summary: parseNodeTestSummary(r.stdout) ?? `exit ${r.status}` });
      } else if (step === 'no-assets') {
        const r = runCmd(process.execPath, ['scripts/check-no-assets.mjs']);
        results.push({ step, ok: r.ok, secs: r.secs, summary: r.stdout.trim().replace(/^check-no-assets:\s*/, '') || `exit ${r.status}` });
      } else if (step === 'score') {
        const r = runCmd(process.execPath, ['scripts/fidelity-score.mjs', '--check']);
        results.push({ step, ok: r.ok, secs: r.secs, summary: r.stdout.trim().replace(/^fidelity-score:\s*/, '') || `exit ${r.status}` });
      } else if (step === 'lockstep') {
        const r = runLockstep();
        lockDetails = r.details;
        results.push({ step, ok: r.ok, secs: r.secs, summary: r.summary });
      } else if (step === 'levels') {
        const outPath = 'out/trace/verify-levels.md';
        const r = runCmd(process.execPath, ['tools/trace/levels.mjs', '--levels', LEVEL_LIST, '--seeds', '1', '--out', outPath]);
        let summary = `exit ${r.status}`;
        if (r.ok) {
          const s = summarizeLevelsReport(readFileSync(path.join(root, outPath), 'utf8'));
          summary = `${s.total} levels (counts ${s.countsOk}/${s.total}, spawns ${s.spawnsOk}/${s.total}, states ${s.statesOk}/${s.total})`;
        }
        results.push({ step, ok: r.ok, secs: r.secs, summary });
      }
      if (!results[results.length - 1].ok) {
        console.error(`step "${step}" FAILED`);
      }
    }
  } finally {
    killLeftovers();
  }

  console.log('\n=== verify-all summary ===');
  console.log('| step | status | time | summary |');
  console.log('|---|---|---|---|');
  for (const r of results) {
    console.log(`| ${r.step} | ${r.ok ? 'PASS' : 'FAIL'} | ${r.secs.toFixed(1)}s | ${r.summary} |`);
  }
  if (lockDetails?.gains.length) {
    console.log('\nLockstep gains:');
    for (const g of lockDetails.gains) console.log(`  + ${g.scenario} (${g.kind}) s${g.seed}: ${g.matchedTicks} -> ${g.actual}`);
  }
  if (lockDetails?.regressions.length) {
    console.log('\nLockstep regressions:');
    for (const x of lockDetails.regressions) console.log(`  - ${x.scenario} (${x.kind}) s${x.seed}: ${x.reason}`);
  }
  process.exit(results.every((r) => r.ok) ? 0 : 1);
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  main();
}
