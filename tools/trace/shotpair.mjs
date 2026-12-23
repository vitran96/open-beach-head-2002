#!/usr/bin/env node
// Capture matched screenshot pairs (orig via bh2-probe, ours via control channel) under out/ and score with pngDiff.
// Usage: node tools/trace/shotpair.mjs --level N [--seed S] [--tick T] [--size 800x600] [--dx N --dy N --aim-ticks K] [--input FILE.json] [--batch LIST.json] [--ui SCREEN] [--orig-png FILE] [--mask x,y,w,h] [--out DIR] [--reuse-orig] [--timeout S]
import { spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { launch } from '../../scripts/ctl-client.mjs';
import { decodePng, pngDiff } from '../../scripts/png.mjs';
import { SCENARIOS, inputFor } from '../../scripts/trace/scenarios.mjs';
import { buildInputBin, compileInputSchedule } from './input.mjs';
import { stageScenarios } from './select.mjs';

export const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');

export function parseSize(s) {
  const m = /^(\d+)x(\d+)$/.exec(String(s ?? ''));
  if (!m) throw new Error(`bad --size "${s}": expected WxH`);
  const w = Number(m[1]), h = Number(m[2]);
  if (w < 640 || h < 480) throw new Error(`--size ${w}x${h} must be >= 640x480`);
  return { w, h, text: `${w}x${h}` };
}

export function parseMask(v) {
  const parts = Array.isArray(v) ? v.map(String) : String(v ?? '').split(',');
  if (parts.length !== 4 || !parts.every((p) => /^\d+$/.test(p))) throw new Error(`bad --mask "${v}": expected x,y,w,h`);
  const [x, y, w, h] = parts.map(Number);
  if (w <= 0 || h <= 0) throw new Error(`--mask ${x},${y},${w},${h} must have w,h > 0`);
  return { x, y, w, h };
}

export function parseArgs(argv) {
  const vals = {}, flags = new Set();
  const VALUE_OPTS = new Set(['level', 'seed', 'tick', 'size', 'dx', 'dy', 'aim-ticks', 'input', 'batch', 'ui', 'orig-png', 'mask', 'out', 'timeout']);
  const BOOL_OPTS = new Set(['reuse-orig']);
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (!a.startsWith('--')) throw new Error(`unexpected argument: ${a}`);
    const k = a.slice(2);
    if (BOOL_OPTS.has(k)) { flags.add(k); continue; }
    if (!VALUE_OPTS.has(k)) throw new Error(`unknown option: ${a}`);
    if (i + 1 >= argv.length) throw new Error(`missing value for ${a}`);
    vals[k] = argv[++i];
  }
  const mask = vals.mask !== undefined ? parseMask(vals.mask) : null;
  const batch = vals.batch ?? null;
  if (batch) {
    const timeout = vals.timeout !== undefined ? Number(vals.timeout) : 120;
    if (!(timeout > 0)) throw new Error(`bad --timeout: ${vals.timeout}`);
    return { batch, out: vals.out ?? null, reuseOrig: flags.has('reuse-orig'), mask, timeout };
  }
  const int = (k, def, lo, hi) => {
    if (vals[k] === undefined) return def;
    if (!/^-?\d+$/.test(vals[k])) throw new Error(`bad --${k}: ${vals[k]}`);
    const v = Number(vals[k]);
    if (v < lo || v > hi) throw new Error(`--${k} out of range [${lo}, ${hi}]: ${v}`);
    return v;
  };
  const ui = vals.ui ?? null;
  if (ui !== null && !/^[\w-]+$/.test(ui)) throw new Error(`bad --ui: ${ui}`);
  const level = vals.level !== undefined ? int('level', 1, 1, 99) : (ui ? null : (() => { throw new Error('missing --level (or --ui)'); })());
  const seed = int('seed', 1, 0, 0xffffffff);
  const tick = int('tick', 60, 0, 100000);
  const size = parseSize(vals.size ?? '800x600');
  const dx = int('dx', 0, -320, 319);
  const dy = int('dy', 0, -240, 239);
  const aimTicks = int('aim-ticks', (dx !== 0 || dy !== 0) ? tick : 0, 0, tick);
  const timeout = vals.timeout !== undefined ? Number(vals.timeout) : 120;
  if (!(timeout > 0)) throw new Error(`bad --timeout: ${vals.timeout}`);
  const input = vals.input ?? null;
  const origPng = vals['orig-png'] ?? null;
  if (!ui && !origPng && size.h !== Math.round(size.w * 3 / 4)) {
    throw new Error(`--size ${size.text} must be 4:3 when capturing orig via bh2-probe`);
  }
  const defaultOut = ui ? `out/shotpair/ui-${ui}` : `out/shotpair/lvl${level}-s${seed}-t${tick}`;
  return { level, seed, tick, size, dx, dy, aimTicks, input, inputSpec: null, ui, origPng, mask, out: vals.out ?? defaultOut, reuseOrig: flags.has('reuse-orig'), timeout };
}

// Enforce all generated PNGs/artifacts stay inside <baseRoot>/out/ (never committed, ADR-0017).
export function resolveOutPaths(outDir, baseRoot = root) {
  const outBase = path.resolve(baseRoot, 'out');
  const dirAbs = path.resolve(baseRoot, outDir);
  const sub = path.relative(outBase, dirAbs);
  if (!sub || sub.startsWith('..') || path.isAbsolute(sub)) throw new Error(`--out must stay under out/: ${outDir}`);
  const dirRel = `out/${sub.split(path.sep).join('/')}`;
  const oursRel = `${dirRel}/ours.png`;
  return {
    dirRel,
    dirAbs,
    origPath: path.join(dirAbs, 'orig.png'),
    oursPath: path.join(dirAbs, 'ours.png'),
    oursRel,
    inputPath: path.join(dirAbs, 'input.bin'),
    metaPath: path.join(dirAbs, 'meta.json'),
  };
}

export function diffShotBuffers(origBuf, oursBuf, mask = null) {
  const a = decodePng(origBuf), b = decodePng(oursBuf);
  let diff;
  if (!mask) {
    diff = pngDiff(a, b);
  } else if (a.w !== b.w || a.h !== b.h) {
    diff = 1;
  } else {
    const mx0 = mask.x, my0 = mask.y, mx1 = mask.x + mask.w, my1 = mask.y + mask.h;
    let bad = 0, total = 0;
    for (let y = 0; y < a.h; y++) {
      for (let x = 0; x < a.w; x++) {
        if (x >= mx0 && x < mx1 && y >= my0 && y < my1) continue;
        total++;
        const p = y * a.w + x;
        for (let c = 0; c < 3; c++) if (Math.abs(a.data[p * a.bpp + c] - b.data[p * b.bpp + c]) > 24) { bad++; break; }
      }
    }
    diff = total ? bad / total : 0;
  }
  return {
    diff,
    diffPct: Number((diff * 100).toFixed(2)),
    sizeMatch: a.w === b.w && a.h === b.h,
    orig: { w: a.w, h: a.h, bpp: a.bpp },
    ours: { w: b.w, h: b.h, bpp: b.bpp },
  };
}

export function diffShotFiles(origPath, oursPath, mask = null) {
  return diffShotBuffers(readFileSync(origPath), readFileSync(oursPath), mask);
}

function loadInputSpec(opts) {
  if (opts.inputSpec) return opts.inputSpec;
  if (!opts.input) return null;
  const p = path.resolve(root, opts.input);
  if (!existsSync(p)) throw new Error(`missing --input: ${opts.input}`);
  return JSON.parse(readFileSync(p, 'utf8'));
}

export async function applyInputSchedule(call, ticks, inputSpec) {
  // BH2I row N is consumed by the frame that yields record N (row 0 joins record 1): step t yields record t+1, so it takes row t+1.
  const { fireTicks, aimAtTick, keysAtTick } = compileInputSchedule(ticks + 1, inputSpec, { tickOffset: -1 });
  let prevAimNonZero = false;
  for (let t = 0; t < ticks; t++) {
    const inp = { ticks: 1 };
    let hasInp = false;
    if (fireTicks.has(t)) { inp['game.fire'] = true; hasInp = true; }
    const aim = aimAtTick.get(t);
    if (aim) {
      inp['game.aim_x'] = aim.dx; inp['game.aim_y'] = aim.dy; hasInp = true;
      prevAimNonZero = (aim.dx !== 0 || aim.dy !== 0);
    } else if (prevAimNonZero) {
      inp['game.aim_x'] = 0; inp['game.aim_y'] = 0; hasInp = true;
      prevAimNonZero = false;
    }
    for (const k of keysAtTick.get(t) ?? []) { inp[`game.${k}`] = true; hasInp = true; }
    if (hasInp) await call('input', inp);
    await call('step', { n: 1 });
  }
}

async function captureOurs(opts, paths, inputSpec) {
  const sock = `out/ctl/sp-${process.pid}.sock`;
  const logFile = path.join(paths.dirRel, 'ours.log');
  // oursIni: obh.ini text for this pair (e.g. "[PLAYER]\nLevel=5\n"), read from a private config dir; launch() gives every game one
  let cfgDir;
  if (opts.oursIni) { cfgDir = mkdtempSync(path.join(os.tmpdir(), 'obh-pair-')); writeFileSync(path.join(cfgDir, 'obh.ini'), opts.oursIni); }
  const g = await launch({ level: opts.level ?? 1, seed: opts.seed, ui: Boolean(opts.ui), size: opts.size.text, sock, logFile, cfgDir });
  const call = async (cmd, args = {}) => {
    const r = await g.call(cmd, args);
    if (!r.ok) throw new Error(`${cmd} failed: ${r.error}`);
    return r;
  };
  try {
    await call('hello');
    await call('pause', { on: true });
    if (opts.ui) {
      await call('ui', { screen: opts.ui });
      // ours menu animation runs on wall-clock dt (src/ui/ui.c ui_flow_tick(GetFrameTime())), so `step N` is N frames, not ticks: use sleepMs
      for (const st of opts.oursSteps ?? []) { if (st.sleepMs) await new Promise((r) => setTimeout(r, st.sleepMs)); else await call(st.cmd, st.args ?? {}); }
    } else {
      await call('level', { n: opts.level, seed: opts.seed });
      if (opts.tick > 0) {
        if (inputSpec) {
          await applyInputSchedule(call, opts.tick, inputSpec);
        } else if (opts.aimTicks > 0 && (opts.dx !== 0 || opts.dy !== 0)) {
          await call('input', { 'game.aim_x': opts.dx, 'game.aim_y': opts.dy });
          await call('step', { n: opts.aimTicks });
          if (opts.aimTicks < opts.tick) {
            await call('input', { 'game.aim_x': 0, 'game.aim_y': 0 });
            await call('step', { n: opts.tick - opts.aimTicks });
          }
        } else {
          await call('step', { n: opts.tick });
        }
      }
    }
    await call('screenshot', { path: paths.oursRel });
    await g.call('quit', {}, 3000).catch(() => {});
  } finally {
    g.close();
    g.kill();
    rmSync(path.resolve(root, sock), { force: true });
    if (cfgDir) rmSync(cfgDir, { recursive: true, force: true });
  }
}

function captureOrig(opts, paths, inputSpec) {
  if (opts.reuseOrig && existsSync(paths.origPath)) return true;
  if (opts.origPng) {
    const src = path.resolve(root, opts.origPng);
    if (!existsSync(src)) throw new Error(`missing --orig-png: ${opts.origPng}`);
    if (src !== paths.origPath) copyFileSync(src, paths.origPath);
    return true;
  }
  if (opts.ui) return false;

  const runName = `shotpair-${process.pid}`;
  const args = [
    `${root}/tools/bh2-probe/run.mjs`,
    '--level', String(opts.level),
    '--ticks', String(opts.tick + 1),
    '--seed', String(opts.seed),
    '--shot', String(opts.tick),
    '--width', String(opts.size.w),
    '--run', runName,
    '--timeout', String(opts.timeout),
  ];
  if (inputSpec) {
    writeFileSync(paths.inputPath, buildInputBin({ ...inputSpec, ticks: Math.max(opts.tick + 1, inputSpec.ticks ?? 0) }));
    args.push('--input', paths.inputPath);
  } else if (opts.dx !== 0 || opts.dy !== 0) {
    writeFileSync(paths.inputPath, buildInputBin({
      ticks: opts.tick + 1,
      events: [{ tick: 0, duration: opts.aimTicks, dx: opts.dx, dy: opts.dy }],
    }));
    args.push('--input', paths.inputPath);
  }
  const r = spawnSync(process.execPath, args, { cwd: root, stdio: 'inherit' });
  if (r.status !== 0) throw new Error(`bh2-probe exited with ${r.status}`);
  copyFileSync(`${root}/out/trace/${runName}/shot.png`, paths.origPath);
  return true;
}

export async function runShotPair(opts) {
  const inputSpec = loadInputSpec(opts);
  const paths = resolveOutPaths(opts.out);
  mkdirSync(paths.dirAbs, { recursive: true });
  const stage = opts.scenario ? stageScenarios([opts.scenario], SCENARIOS) : null, assetDir = process.env.BH_ASSET_DIR;
  let hasOrig;
  try {
    if (stage) process.env.BH_ASSET_DIR = stage.scenDir;
    hasOrig = captureOrig(opts, paths, inputSpec);
    await captureOurs(opts, paths, inputSpec);
  } finally {
    if (stage) { stage.restore(); if (assetDir === undefined) delete process.env.BH_ASSET_DIR; else process.env.BH_ASSET_DIR = assetDir; }
  }
  const comparison = hasOrig ? diffShotFiles(paths.origPath, paths.oursPath, opts.mask ?? null) : null;
  const summary = {
    ...(opts.name ? { name: opts.name } : {}),
    ...(opts.rows ? { rows: opts.rows } : {}),
    level: opts.level,
    seed: opts.seed,
    tick: opts.tick,
    ui: opts.ui,
    size: opts.size.text,
    dx: opts.dx,
    dy: opts.dy,
    aimTicks: opts.aimTicks,
    hasInput: Boolean(inputSpec),
    ...(opts.mask ? { mask: opts.mask } : {}),
    orig: hasOrig ? path.relative(root, paths.origPath) : null,
    ours: paths.oursRel,
    comparison,
  };
  writeFileSync(paths.metaPath, JSON.stringify(summary, null, 2) + '\n');
  return summary;
}

// steps (ui pairs): { click: [x, y] } | { key, action? } | { wait: frames } | { sleepMs } -> the oursSteps calls run after `ui`.
export function stepsToOursSteps(steps) {
  return steps.flatMap((s, i) => {
    // click = move (hover) + short wait + press: a press in the same frame as the move does not register on the button
    if (Array.isArray(s.click)) {
      const [x, y] = s.click;
      return [{ cmd: 'mouse', args: { x, y } }, { sleepMs: 150 }, { cmd: 'mouse', args: { x, y, action: 'press' } }];
    }
    if (s.key !== undefined) return [{ cmd: 'key', args: s.action ? { key: s.key, action: s.action } : { key: s.key } }];
    if (Number.isInteger(s.wait) && s.wait > 0) return [{ cmd: 'step', args: { n: s.wait } }];
    if (s.sleepMs > 0) return [{ sleepMs: s.sleepMs }];
    throw new Error(`steps[${i}] needs click [x,y], key, wait (frames) or sleepMs: ${JSON.stringify(s)}`);
  });
}

export function normalizeBatchEntries(raw, defaults = {}) {
  const list = Array.isArray(raw) ? raw : raw?.pairs;
  if (!Array.isArray(list) || !list.length) throw new Error('batch list must be a non-empty array or { pairs: [...] }');
  return list.map((e, idx) => {
    const size = parseSize(e.size ?? '800x600');
    const ui = e.ui ?? null;
    // scenario: a lockstep scenario by name; it gives the level text, its number and the seed's input (the entry's own inputSpec wins)
    const sc = e.scenario ? SCENARIOS[e.scenario] : null;
    if (e.scenario && !sc) throw new Error(`batch[${idx}] unknown scenario: ${e.scenario}`);
    if (sc) e = { ...e, level: sc.levelNo, inputSpec: e.inputSpec ?? inputFor(sc, e.seed ?? 1) };
    if (!ui && (!Number.isInteger(e.level) || e.level < 1 || e.level > 99)) throw new Error(`batch[${idx}] bad level: ${e.level}`);
    const tick = e.tick ?? 60;
    const dx = e.dx ?? 0, dy = e.dy ?? 0;
    const aimTicks = e.aimTicks ?? ((dx !== 0 || dy !== 0) ? tick : 0);
    const out = e.out ?? (ui ? `out/shotpair/ui-${ui}` : `out/shotpair/${e.name ?? `pair-${idx}`}`);
    resolveOutPaths(out);
    return {
      name: e.name ?? `pair-${idx}`,
      rows: e.rows ?? [],
      scenario: e.scenario ?? null,
      level: ui ? null : e.level,
      seed: e.seed ?? 1,
      tick,
      size,
      dx,
      dy,
      aimTicks,
      input: e.input ?? null,
      inputSpec: e.inputSpec ?? null,
      ui,
      origPng: e.origPng ?? null,
      mask: e.mask !== undefined ? parseMask(e.mask) : (defaults.mask ?? null),
      oursSteps: e.steps ? stepsToOursSteps(e.steps) : (e.oursSteps ?? null),
      oursIni: e.oursIni ?? null,
      out,
      reuseOrig: e.reuseOrig ?? Boolean(defaults.reuseOrig),
      timeout: e.timeout ?? defaults.timeout ?? 120,
    };
  });
}

async function runBatch(opts) {
  const raw = JSON.parse(readFileSync(path.resolve(root, opts.batch), 'utf8'));
  const entries = normalizeBatchEntries(raw, opts);
  const results = [];
  for (const entry of entries) results.push(await runShotPair(entry));
  if (opts.out) {
    const outAbs = path.resolve(root, opts.out);
    const outBase = path.resolve(root, 'out');
    const rel = path.relative(outBase, outAbs);
    if (!rel || rel.startsWith('..') || path.isAbsolute(rel)) throw new Error(`--out must stay under out/: ${opts.out}`);
    mkdirSync(path.dirname(outAbs), { recursive: true });
    writeFileSync(outAbs, JSON.stringify(results, null, 2) + '\n');
  }
  return results;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  try {
    const opts = parseArgs(process.argv.slice(2));
    const res = opts.batch ? await runBatch(opts) : await runShotPair(opts);
    console.log(JSON.stringify(res, null, 2));
  } catch (e) {
    console.error(`shotpair.mjs: ${e.message}`);
    process.exit(2);
  }
}
