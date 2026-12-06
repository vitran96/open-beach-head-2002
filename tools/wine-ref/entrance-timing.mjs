#!/usr/bin/env node
// Time the original's front-end door animations under Xvfb + Wine (UI-03, SPEC-UI-084a/084b). Original only.
//   node tools/wine-ref/entrance-timing.mjs [--mode entrance|sub] [--runs N] [--fps 60] [--out out/ref/entrance-timing]
// Per run: fresh copy of the game, skip intro, ffmpeg x11grab (PNG sequence, wall-clock pts via showinfo), click, record.
// entrance: click LOAD GAME on the title. sub: reach main, open OPTIONS, click the Video row (doors open), hold, EXIT (doors close).
// Writes <out>/<mode>/runK/{f0001.png..,frames.json} and <out>/<mode>/summary.json. Never touches out/wine/game.
import { spawn, spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, openSync, readFileSync, readdirSync, rmSync, writeFileSync, writeSync } from 'node:fs';
import path from 'node:path';
import { has, SOFT_GPU } from '../../scripts/lib.mjs';
import { decodePng } from '../../scripts/png.mjs';
import { inspectPng, root } from './menu-shots.mjs';

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const argv = process.argv.slice(2);
const opt = (n, d) => { const i = argv.indexOf(`--${n}`); return i >= 0 ? argv[i + 1] : d; };
const mode = opt('mode', 'entrance'), runs = Number(opt('runs', '4')), fps = Number(opt('fps', '60'));
const outRoot = path.resolve(root, opt('out', 'out/ref/entrance-timing'));
if (!outRoot.startsWith(`${root}/out/`)) throw new Error('--out must stay under out/');
if (!['entrance', 'sub'].includes(mode)) throw new Error(`bad --mode ${mode}`);

// Frame analysis: pixels differing by > 24 between consecutive frames, whole frame and per band.
// Pull-down text fades (and the lit bar) change after the doors stop, so the door signal is the whole frame
// minus the pull-down/bar area (y < 130 and y > 440 are masked out, see summary).
export function analyse(dir, times) {
  const files = readdirSync(dir).filter((f) => /^f\d+\.png$/.test(f)).sort();
  let prev = null; const rows = [];
  files.forEach((f, i) => {
    const d = decodePng(readFileSync(path.join(dir, f)));
    let all = 0, mid = 0;
    if (prev) for (let y = 0; y < d.h; y++) for (let x = 0; x < d.w; x++) {
      const o = (y * d.w + x) * d.bpp;
      if (Math.abs(d.data[o] - prev.data[o]) > 24 || Math.abs(d.data[o + 1] - prev.data[o + 1]) > 24 || Math.abs(d.data[o + 2] - prev.data[o + 2]) > 24) { all++; if (y >= 130 && y <= 440) mid++; }
    }
    rows.push({ i, file: f, t: times[i], all, mid });
    prev = d;
  });
  return rows;
}

async function oneRun(k, outDir) {
  const runDir = path.join(outDir, `run${k}`);
  rmSync(runDir, { recursive: true, force: true }); mkdirSync(runDir, { recursive: true });
  const copyDir = `${root}/out/trace/menu-copy`;
  rmSync(copyDir, { recursive: true, force: true });
  cpSync(`${root}/out/wine/game`, copyDir, { recursive: true });
  rmSync(`${copyDir}/BeachheadIn`, { force: true });
  const useNix = !has('wine'), NIX = ['develop', '--offline', '-c', 'env'], prefix = `${root}/out/wine/prefix`;
  const xdo = spawnSync(useNix ? 'nix' : 'which', useNix ? ['develop', '--offline', '-c', 'which', 'xdotool'] : ['xdotool'], { encoding: 'utf8' }).stdout.trim().split('\n').pop();
  let n = 90; while (existsSync(`/tmp/.X11-unix/X${n}`)) n++;
  const D = `:${n}`, log = openSync(`${runDir}/run.log`, 'w'), kids = [];
  const killWine = () => { const [c, a] = useNix ? ['nix', [...NIX, `WINEPREFIX=${prefix}`, 'wineserver', '-k']] : ['wineserver', ['-k']]; spawnSync(c, a, { stdio: 'ignore' }); };
  const cleanup = () => { for (const p of kids) try { process.kill(-p.pid, 'SIGTERM'); } catch {} killWine(); };
  try {
    kids.push(spawn('nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', 'LIBGL_DRIVERS_PATH=/usr/lib64/dri', 'LIBGL_ALWAYS_SOFTWARE=1', 'Xvfb', D, '-screen', '0', '640x480x24', '-nolisten', 'tcp', '+extension', 'GLX', '+iglx'], { detached: true, stdio: ['ignore', log, log] }));
    for (let i = 0; i < 100 && !existsSync(`/tmp/.X11-unix/X${n}`); i++) await sleep(100);
    if (!existsSync(`/tmp/.X11-unix/X${n}`)) throw new Error('Xvfb did not start');
    const env = { ...process.env, WINEPREFIX: prefix, WINEDEBUG: '-all', ...SOFT_GPU, DISPLAY: D }; delete env.WAYLAND_DISPLAY;
    killWine();
    const kv = [`WINEPREFIX=${prefix}`, 'WINEDEBUG=-all', `DISPLAY=${D}`, ...Object.entries(SOFT_GPU).map(([a, v]) => `${a}=${v}`)];
    const [c, a] = useNix ? ['nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', ...kv, 'wine', 'BH2002.exe']] : ['wine', ['BH2002.exe']];
    const game = spawn(c, a, { cwd: copyDir, env, detached: true, stdio: ['ignore', log, log] }); kids.push(game);
    const xd = (args) => spawnSync(xdo, args, { env, encoding: 'utf8' });
    const grab = (p) => spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-video_size', '640x480', '-i', D, '-frames:v', '1', p]);
    const probe = path.join(runDir, 'probe.png'); const dl = Date.now() + 120000;
    for (let ready = false; !ready;) {
      if (game.exitCode !== null || Date.now() > dl) throw new Error('game did not draw');
      await sleep(500); grab(probe);
      try { const s = inspectPng(readFileSync(probe)); ready = !s.uniform && s.mean1000 > 1.5; } catch {}
    }
    rmSync(probe, { force: true });
    const wins = xd(['search', '--onlyvisible', '--name', '.']).stdout.trim().split('\n').filter(Boolean);
    if (wins.length) xd(['windowfocus', wins.at(-1)]);
    const click = async (x, y) => { xd(['mousemove', String(x), String(y)]); await sleep(100); xd(['mousedown', '1']); await sleep(50); xd(['mouseup', '1']); return Date.now(); };

    await sleep(3500); await click(320, 240);          // skip intro
    await sleep(2500);                                  // title settled
    if (mode === 'sub') { await click(505, 448); await sleep(5000); await click(242, 19); await sleep(3000); }   // main, OPTIONS pull-down
    const times = [];
    let t0 = null, buf = '';
    const ff = spawn('ffmpeg', ['-y', '-nostats', '-use_wallclock_as_timestamps', '1', '-f', 'x11grab', '-framerate', String(fps), '-video_size', '640x480', '-i', D,
      '-vf', 'showinfo', '-fps_mode', 'passthrough', `${runDir}/f%04d.png`], { stdio: ['ignore', 'ignore', 'pipe'] });
    ff.stderr.on('data', (d) => {
      buf += d; const lines = buf.split('\n'); buf = lines.pop();
      for (const l of lines) { const m = /pts_time:([\d.]+)/.exec(l); if (m && /Parsed_showinfo.*n:/.test(l)) { if (t0 === null) t0 = Date.now(); times.push(Number(m[1])); } }
    });
    while (t0 === null) await sleep(20);
    await sleep(600);
    const clicks = [];
    if (mode === 'entrance') { clicks.push({ what: 'LOAD GAME', ms: await click(505, 448) - t0 }); await sleep(3500); }
    else {
      clicks.push({ what: 'OPTIONS>Video row', ms: await click(318, 211) - t0 }); await sleep(2500);
      clicks.push({ what: 'EXIT', ms: await click(438, 421) - t0 }); await sleep(2500);
    }
    ff.kill('SIGINT'); await new Promise((r) => ff.once('exit', r));
    const rows = analyse(runDir, times);
    writeFileSync(`${runDir}/frames.json`, JSON.stringify({ clicks, rows }));
    return { clicks, rows };
  } finally { cleanup(); }
}

const outDir = path.join(outRoot, mode); mkdirSync(outDir, { recursive: true });
const all = [];
for (let k = 1; k <= runs; k++) { all.push(await oneRun(k, outDir)); console.log(`run ${k}: ${all.at(-1).rows.length} frames`); }
writeFileSync(`${outDir}/all.json`, JSON.stringify(all));
// Summary per click: window = click .. next click (or end). A "change" is a frame with >= 100 pixels differing from its predecessor.
const med = (a) => { const s = [...a].sort((x, y) => x - y); return s[s.length >> 1]; };
const summary = all.map((r) => r.clicks.map((c, j) => {
  const t0 = c.ms / 1000, t1 = (r.clicks[j + 1]?.ms ?? 1e9) / 1000;
  const ch = r.rows.filter((x) => x.i > 0 && x.t >= t0 - 0.1 && x.t < t1 && x.all >= 100);
  const ts = ch.map((x) => x.t), gaps = ts.slice(1).map((t, i) => t - ts[i]);
  return { click: c.what, changes: ch.length, firstAfterClick: +(ts[0] - t0).toFixed(3), clickToLast: +(ts.at(-1) - t0).toFixed(3), firstToLast: +(ts.at(-1) - ts[0]).toFixed(3), medianGap: +med(gaps).toFixed(3), maxGap: +Math.max(...gaps).toFixed(3) };
}));
writeFileSync(`${outDir}/summary.json`, JSON.stringify(summary, null, 1));
for (const [k, s] of summary.entries()) console.log(`run ${k + 1}`, JSON.stringify(s));
console.log(`wrote ${outDir}`);
