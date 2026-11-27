#!/usr/bin/env node
// Capture matched screenshot pairs (orig via bh2-probe, ours via control channel) under out/ and score with pngDiff.
// Usage: node tools/trace/shotpair.mjs --level N [--seed S] [--tick T] [--size 800x600] [--dx N --dy N --aim-ticks K] [--ui SCREEN] [--orig-png FILE] [--out DIR] [--reuse-orig] [--timeout S]
import { spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { launch } from '../../scripts/ctl-client.mjs';
import { decodePng, pngDiff } from '../../scripts/png.mjs';
import { buildInputBin } from './input.mjs';

export const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');

export function parseSize(s) {
  const m = /^(\d+)x(\d+)$/.exec(String(s ?? ''));
  if (!m) throw new Error(`bad --size "${s}": expected WxH`);
  const w = Number(m[1]), h = Number(m[2]);
  if (w < 640 || h < 480) throw new Error(`--size ${w}x${h} must be >= 640x480`);
  return { w, h, text: `${w}x${h}` };
}

export function parseArgs(argv) {
  const vals = {}, flags = new Set();
  const VALUE_OPTS = new Set(['level', 'seed', 'tick', 'size', 'dx', 'dy', 'aim-ticks', 'ui', 'orig-png', 'out', 'timeout']);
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
  const origPng = vals['orig-png'] ?? null;
  if (!ui && !origPng && size.h !== Math.round(size.w * 3 / 4)) {
    throw new Error(`--size ${size.text} must be 4:3 when capturing orig via bh2-probe`);
  }
  const defaultOut = ui ? `out/shotpair/ui-${ui}` : `out/shotpair/lvl${level}-s${seed}-t${tick}`;
  return { level, seed, tick, size, dx, dy, aimTicks, ui, origPng, out: vals.out ?? defaultOut, reuseOrig: flags.has('reuse-orig'), timeout };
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

export function diffShotBuffers(origBuf, oursBuf) {
  const a = decodePng(origBuf), b = decodePng(oursBuf);
  const diff = pngDiff(a, b);
  return {
    diff,
    diffPct: Number((diff * 100).toFixed(2)),
    sizeMatch: a.w === b.w && a.h === b.h,
    orig: { w: a.w, h: a.h, bpp: a.bpp },
    ours: { w: b.w, h: b.h, bpp: b.bpp },
  };
}

export function diffShotFiles(origPath, oursPath) {
  return diffShotBuffers(readFileSync(origPath), readFileSync(oursPath));
}

async function captureOurs(opts, paths) {
  const sock = `out/ctl/sp-${process.pid}.sock`;
  const logFile = path.join(paths.dirRel, 'ours.log');
  const g = await launch({ level: opts.level ?? 1, seed: opts.seed, ui: Boolean(opts.ui), size: opts.size.text, sock, logFile });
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
    } else {
      await call('level', { n: opts.level, seed: opts.seed });
      if (opts.tick > 0) {
        if (opts.aimTicks > 0 && (opts.dx !== 0 || opts.dy !== 0)) {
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
  }
}

function captureOrig(opts, paths) {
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
  if (opts.dx !== 0 || opts.dy !== 0) {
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
  const paths = resolveOutPaths(opts.out);
  mkdirSync(paths.dirAbs, { recursive: true });
  const hasOrig = captureOrig(opts, paths);
  await captureOurs(opts, paths);
  const comparison = hasOrig ? diffShotFiles(paths.origPath, paths.oursPath) : null;
  const summary = {
    level: opts.level,
    seed: opts.seed,
    tick: opts.tick,
    ui: opts.ui,
    size: opts.size.text,
    dx: opts.dx,
    dy: opts.dy,
    aimTicks: opts.aimTicks,
    orig: hasOrig ? path.relative(root, paths.origPath) : null,
    ours: paths.oursRel,
    comparison,
  };
  writeFileSync(paths.metaPath, JSON.stringify(summary, null, 2) + '\n');
  return summary;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  try {
    const opts = parseArgs(process.argv.slice(2));
    const res = await runShotPair(opts);
    console.log(JSON.stringify(res, null, 2));
  } catch (e) {
    console.error(`shotpair.mjs: ${e.message}`);
    process.exit(2);
  }
}
