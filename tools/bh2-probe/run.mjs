#!/usr/bin/env node
// Run a COPY of the original BH2.exe under Wine with probe.dll injected: per-tick trace in out/trace/<run>/ticks.bin.
//   node tools/bh2-probe/run.mjs --level N [--ticks T] [--seed S] [--run NAME] [--shot [TICK] | --shot-tick TICK] [--width W] [--slot N] [--recopy] [--no-build] [--timeout SECONDS]
// out/wine/game is hashed before and after and never run. The game runs from out/trace/game-copy (or game-copy-N with --slot N).
// --shot TICK / --shot-tick TICK writes shot.png at exact tick TICK; bare --shot writes shot.png at half the timeout.
import { spawn, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { cpSync, existsSync, mkdirSync, openSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { fileURLToPath, pathToFileURL } from 'node:url';
import path from 'node:path';
import { has, SOFT_GPU } from '../../scripts/lib.mjs';

export const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const winPath = (p) => `Z:${p.replaceAll('/', '\\')}`;
const sha = (f) => createHash('sha256').update(readFileSync(f)).digest('hex');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

export function slotPaths(slot, baseRoot = root) {
  if (slot === undefined) {
    return {
      copy: `${baseRoot}/out/trace/game-copy`,
      prefix: `${baseRoot}/out/wine/prefix`,
      displayStart: 90,
    };
  }
  return {
    copy: `${baseRoot}/out/trace/game-copy-${slot}`,
    prefix: `${baseRoot}/out/wine/prefix-${slot}`,
    displayStart: 90 + (slot - 1) * 10,
  };
}

export function parseArgs(argv) {
  const opt = (n) => { const i = argv.indexOf(`--${n}`); return i < 0 ? undefined : argv[i + 1]; };
  const flag = (n) => argv.includes(`--${n}`);
  const shotArg = opt('shot-tick') ?? opt('shot');
  const shotTick = shotArg !== undefined && !shotArg.startsWith('--') ? shotArg : undefined;
  const shotHalf = shotTick === undefined && flag('shot');
  const level = opt('level'), ticks = opt('ticks') ?? (shotTick !== undefined ? String(Number(shotTick) + 1) : undefined);
  const seed = opt('seed') ?? '0', name = opt('run'), inputFile = opt('input'), widthArg = opt('width');
  const slotArg = opt('slot');
  const timeoutS = Number(opt('timeout') ?? 120), traceVersion = opt('trace-version');   // 1 = old trace without rand callers (compat checks)
  if (!/^\d+$/.test(level ?? '') || !/^\d+$/.test(ticks ?? '') || !/^\d+$/.test(seed) || !(timeoutS > 0)
    || (shotTick !== undefined && (!/^\d+$/.test(shotTick) || Number(shotTick) >= Number(ticks)))
    || (widthArg !== undefined && (!/^\d+$/.test(widthArg) || Number(widthArg) < 320))
    || (slotArg !== undefined && (!/^\d+$/.test(slotArg) || Number(slotArg) < 1))
    || (traceVersion !== undefined && !/^[12]$/.test(traceVersion))) {
    throw new Error('usage: node tools/bh2-probe/run.mjs --level N [--ticks T] [--seed S] [--input FILE] [--trace-version 1|2] [--run NAME] [--shot [TICK] | --shot-tick TICK] [--width W] [--slot N] [--recopy] [--no-build] [--timeout SECONDS]');
  }
  if (name !== undefined && !/^[\w.-]+$/.test(name)) throw new Error('--run must match [A-Za-z0-9_.-]+');
  if (name === 'game-copy' || /^game-copy-\d+$/.test(name ?? '')) throw new Error('--run game-copy is the game copy, not a run dir');
  return {
    level, ticks, seed, name, inputFile, widthArg, shotTick, shotHalf, timeoutS, traceVersion,
    slot: slotArg !== undefined ? Number(slotArg) : undefined,
    recopy: flag('recopy'),
    noBuild: flag('no-build'),
  };
}

async function main(argv = process.argv.slice(2)) {
  let opts;
  try { opts = parseArgs(argv); } catch (e) { console.error(e.message); process.exit(2); }
  const { level, ticks, seed, name, inputFile, widthArg, shotTick, shotHalf, timeoutS, traceVersion, slot, recopy, noBuild } = opts;
  const orig = `${root}/out/wine/game/BH2Game/BH2.exe`;
  const { copy, prefix, displayStart } = slotPaths(slot);
  const copyExe = `${copy}/BH2Game/BH2.exe`;
  const probeDir = `${root}/out/bh2-probe`;

  // 1. fresh copy of the game for running; the original must not change
  const hash0 = sha(orig);
  if (recopy || !existsSync(copyExe)) {
    rmSync(copy, { recursive: true, force: true });
    mkdirSync(path.dirname(copy), { recursive: true });
    cpSync(`${root}/out/wine/game`, copy, { recursive: true });
  }
  if (sha(orig) !== hash0) throw new Error('original BH2.exe changed');
  const defaultPrefix = `${root}/out/wine/prefix`;
  if (prefix !== defaultPrefix && !existsSync(prefix)) {
    if (existsSync(defaultPrefix)) cpSync(defaultPrefix, prefix, { recursive: true, verbatimSymlinks: true });
    else mkdirSync(prefix, { recursive: true });
  }
  const ini = `${copy}/BH2Game/BeachheadIn`;
  let W = widthArg ? Number(widthArg) : 1024;
  if (widthArg) {
    const lines = existsSync(ini) ? readFileSync(ini, 'latin1').split(/\r?\n/) : [level, String(W), '1', '0', '1', '16'];
    lines[1] = String(W);
    writeFileSync(ini, lines.slice(0, 6).join('\r\n') + '\r\n');
  } else if (existsSync(ini)) {
    const w = Number(readFileSync(ini, 'latin1').split(/\r?\n/)[1]);
    if (w >= 320 && w <= 2048) W = w;
  }
  const H = Math.round(W * 3 / 4);

  // 2. probe build (launch.exe, probe.dll)
  if (!noBuild || !existsSync(`${probeDir}/launch.exe`) || !existsSync(`${probeDir}/probe.dll`)) {
    const b = spawnSync(process.execPath, [`${root}/tools/bh2-probe/build.mjs`], { cwd: root, stdio: 'inherit' });
    if (b.status !== 0) throw new Error('tools/bh2-probe/build.mjs failed');
  }
  for (const f of ['launch.exe', 'probe.dll']) if (!existsSync(`${probeDir}/${f}`)) throw new Error(`missing ${f} after build`);

  // 3. run dir (overwritten when it exists)
  const run = name ?? `level${level}-${new Date().toISOString().replace(/[:.]/g, '-')}`;
  const runDir = `${root}/out/trace/${run}`;
  rmSync(runDir, { recursive: true, force: true });
  mkdirSync(runDir, { recursive: true });

  // 4. private Xvfb + Wine with the project prefix; without a wine on PATH, go through the nix dev shell (as lib.mjs wine() does)
  const useNix = !has('wine');
  const NIX = ['develop', '--offline', root, '-c', 'env'];
  const ours = { WINEPREFIX: prefix, WINEDEBUG: process.env.WINEDEBUG ?? '-all', ...SOFT_GPU,
    BH_PROBE_OUT: winPath(runDir), BH_PROBE_TICKS: ticks, BH_PROBE_SEED: seed, BH_PROBE_LEVEL: level };
  if (traceVersion) ours.BH_PROBE_TRACE_VERSION = traceVersion;
  if (inputFile) ours.BH_PROBE_INPUT = winPath(path.resolve(inputFile));
  if (shotTick !== undefined) ours.BH_PROBE_SHOT_TICK = shotTick;
  let n = displayStart; while (existsSync(`/tmp/.X11-unix/X${n}`)) n++;
  const D = `:${n}`;
  ours.DISPLAY = D;
  const env = { ...process.env, ...ours };
  delete env.WAYLAND_DISPLAY;
  const kv = Object.entries(ours).map(([k, v]) => `${k}=${v}`);
  const log = openSync(`${runDir}/run.log`, 'a');
  const stdio = ['ignore', log, log];
  const kids = [];
  let cleaned = false;
  const cleanup = () => {
    if (cleaned) return; cleaned = true;
    for (const p of kids) try { process.kill(-p.pid, 'SIGTERM'); } catch {}
    const [c, a] = useNix ? ['nix', [...NIX, `WINEPREFIX=${prefix}`, 'wineserver', '-k']] : ['wineserver', ['-k']];
    spawnSync(c, a, { env, stdio: 'ignore' }); // our prefix only
  };
  process.once('SIGINT', () => { cleanup(); process.exit(130); });
  process.once('SIGTERM', () => { cleanup(); process.exit(143); });
  process.once('exit', cleanup);   // no leaked game/Xvfb on any exit path (VL-08)
  const spawnErr = (what) => (e) => console.error(`run.mjs: cannot start ${what}: ${e.message}`);
  let status = null;
  try {
    const xvfb = spawn('nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', 'LIBGL_DRIVERS_PATH=/usr/lib64/dri', 'LIBGL_ALWAYS_SOFTWARE=1',
      'Xvfb', D, '-screen', '0', `${W}x${H}x24`, '-nolisten', 'tcp', '+extension', 'GLX', '+iglx'], { detached: true, stdio });
    xvfb.on('error', spawnErr('Xvfb'));
    kids.push(xvfb);
    for (let i = 0; i < 100 && !existsSync(`/tmp/.X11-unix/X${n}`); i++) await sleep(100);
    if (!existsSync(`/tmp/.X11-unix/X${n}`)) throw new Error('Xvfb did not start');

    const args = [winPath(`${probeDir}/launch.exe`), winPath(copyExe), winPath(`${probeDir}/probe.dll`)];
    const [c, a] = useNix ? ['nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', ...kv, 'wine', ...args]] : ['wine', args];
    const game = spawn(c, a, { cwd: path.dirname(copyExe), env, detached: true, stdio });
    kids.push(game);
    const exited = new Promise((r) => { game.on('exit', (code) => r(code)); game.on('error', (e) => { spawnErr(c)(e); r(1); }); });
    let timer, shotPoll;
    const timedOut = new Promise((r) => { timer = setTimeout(() => r('timeout'), timeoutS * 1000); });
    const grabShot = () => spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-video_size', `${W}x${H}`, '-i', D, '-frames:v', '1', `${runDir}/shot.png`], { stdio: 'inherit' });
    if (shotTick !== undefined) {
      const ready = `${runDir}/shot.ready`, done = `${runDir}/shot.done`;
      let grabbed = false;
      shotPoll = setInterval(() => {
        if (grabbed || !existsSync(ready)) return;
        grabbed = true;
        clearInterval(shotPoll);
        setTimeout(() => {
          if (game.exitCode === null && game.signalCode === null) grabShot();
          writeFileSync(done, '');
        }, 50);
      }, 25);
      shotPoll.unref();
    } else if (shotHalf) {
      setTimeout(() => { if (game.exitCode === null && game.signalCode === null) grabShot(); }, timeoutS * 500).unref();
    }
    const res = await Promise.race([exited, timedOut]);
    clearTimeout(timer);
    clearInterval(shotPoll);
    status = res === 'timeout' ? 'timeout' : res;
  } finally {
    cleanup(); // Xvfb and the game are killed on every path
  }

  // 5. outputs and checks
  if (sha(orig) !== hash0) throw new Error('original BH2.exe changed while running');
  const tf = `${runDir}/ticks.bin`;
  if (!existsSync(tf)) throw new Error(`missing ${tf} (see ${runDir}/run.log)`);
  console.log(`${tf} ${statSync(tf).size} bytes`);
  if (status !== 0) throw new Error(`game ${status === 'timeout' ? `timed out after ${timeoutS} s` : `exited with ${status}`} (see ${runDir}/run.log)`);
  if (shotTick !== undefined && !existsSync(`${runDir}/shot.png`)) throw new Error(`missing ${runDir}/shot.png (see ${runDir}/run.log)`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  main().catch((e) => { console.error(`run.mjs: ${e.message}`); process.exitCode = 1; });
}
