#!/usr/bin/env node
// Capture 640x480 front-end screenshots of original BH2002.exe / bh2.ews under Xvfb + Wine + xdotool.
// Outputs stay in out/ref/menu-*.png (gitignored). Never modifies out/wine/game.
//   node tools/wine-ref/menu-shots.mjs [--out DIR] [--timeout SECONDS]
import { spawn, spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, openSync, readFileSync, rmSync, writeSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { has, SOFT_GPU } from '../../scripts/lib.mjs';
import { decodePng } from '../../scripts/png.mjs';

export function inspectPng(buf) {
  const { w, h, bpp, data } = decodePng(buf);
  const n = w * h;
  let sum = 0, uniform = true;
  const r0 = data[0], g0 = data[1], b0 = data[2];
  for (let p = 0; p < n; p++) {
    const o = p * bpp;
    const r = data[o], g = data[o + 1], b = data[o + 2];
    sum += (r + g + b) / (3 * 255);
    if (uniform && (r !== r0 || g !== g0 || b !== b0)) uniform = false;
  }
  return { w, h, uniform, mean1000: (sum / n) * 1000 };
}

export function assertCapturedPngValid(pngPath, label = path.basename(pngPath)) {
  const stats = inspectPng(readFileSync(pngPath));
  if (stats.uniform) throw new Error(`${label}: captured PNG is all one colour`);
  if (stats.mean1000 <= 1.5) throw new Error(`${label}: captured PNG is blank/black (mean*1000=${stats.mean1000.toFixed(3)})`);
  return stats;
}

export const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');

// 640x480 canvas click sequence grounded in spec/ui/frontend.md (SPEC-UI-060, 060b, 070, 071, 082).
export const MENU_STEPS = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },                    // left click skips intro (SPEC-UI-081)
  { name: 'title', waitMs: 2500, shot: 'title.png', action: ['click', 505, 448] },     // LOAD GAME -> entrance + FILE pull-down
  { name: 'file', waitMs: 2200, shot: 'file.png', action: ['click', 165, 19] },         // close FILE pull-down -> clean main
  { name: 'main', waitMs: 500, shot: 'main.png', action: ['click', 242, 19] },          // open OPTIONS pull-down
  { name: 'options', waitMs: 900, shot: 'options.png', action: ['click', 318, 211] },   // Video page
  { name: 'video', waitMs: 900, shot: 'video.png', action: ['click', 438, 421] },       // EXIT -> main
  { name: 'opt-audio-1', waitMs: 900, action: ['click', 242, 19] },
  { name: 'opt-audio-2', waitMs: 400, action: ['click', 318, 237] },                    // Audio page
  { name: 'audio', waitMs: 900, shot: 'audio.png', action: ['click', 438, 421] },       // EXIT -> main
  { name: 'opt-ctl-1', waitMs: 900, action: ['click', 242, 19] },
  { name: 'opt-ctl-2', waitMs: 400, action: ['click', 318, 263] },                      // Controls page
  { name: 'controls', waitMs: 900, shot: 'controls.png', action: ['click', 438, 421] }, // EXIT -> main
  { name: 'help-open', waitMs: 900, action: ['click', 396, 19] },                       // open HELP pull-down
  { name: 'help', waitMs: 900, shot: 'help.png', action: ['click', 318, 237] },         // Overview deck
  { name: 'overview', waitMs: 900, shot: 'overview.png', action: ['click', 438, 421] }, // EXIT -> main
  { name: 'weapons-open', waitMs: 900, action: ['click', 219, 461] },                   // WEAPONS CHART
  { name: 'weapons', waitMs: 900, shot: 'weapons.png', action: ['click', 438, 421] },   // EXIT -> main
  { name: 'scores-open', waitMs: 900, action: ['click', 425, 461] },                    // SCORE CHART
  { name: 'scores', waitMs: 900, shot: 'scores.png', action: ['click', 438, 421] },     // EXIT -> main
  { name: 'credits-open', waitMs: 900, action: ['click', 319, 19] },                    // CREDITS
  { name: 'credits', waitMs: 900, shot: 'credits.png', action: ['click', 438, 421] },   // EXIT -> main
  { name: 'quit-open', waitMs: 900, action: ['click', 473, 19] },                       // QUIT -> final card (3 s)
  { name: 'final', waitMs: 1200, shot: 'final.png' },
];

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function main() {
  const argv = process.argv.slice(2);
  const opt = (n, d) => { const i = argv.indexOf(`--${n}`); return i >= 0 ? argv[i + 1] : d; };
  const outDir = path.resolve(root, opt('out', 'out/ref/menu-shots'));
  const timeoutS = Number(opt('timeout', '120'));
  if (!outDir.startsWith(`${root}/out/`)) throw new Error('--out must stay under out/');
  if (!(timeoutS > 0)) throw new Error(`bad --timeout: ${timeoutS}`);

  const origDir = `${root}/out/wine/game`;
  if (!existsSync(`${origDir}/BH2002.exe`)) throw new Error('missing out/wine/game/BH2002.exe (run wine-setup.mjs)');
  const copyDir = `${root}/out/trace/menu-copy`;
  rmSync(copyDir, { recursive: true, force: true });
  mkdirSync(path.dirname(copyDir), { recursive: true });
  cpSync(origDir, copyDir, { recursive: true });
  rmSync(`${copyDir}/BeachheadIn`, { force: true });
  mkdirSync(outDir, { recursive: true });

  const useNix = !has('wine');
  const NIX = ['develop', '--offline', `path:${root}`, '-c', 'env']; // path: avoids git+file on jj workspaces
  const prefix = `${root}/out/wine/prefix`;
  const xdo = spawnSync(useNix ? 'nix' : 'which', useNix ? ['develop', '--offline', `path:${root}`, '-c', 'which', 'xdotool'] : ['xdotool'], { encoding: 'utf8' }).stdout.trim().split('\n').pop();
  if (!xdo || !xdo.startsWith('/')) throw new Error('xdotool not found');

  let n = 90; while (existsSync(`/tmp/.X11-unix/X${n}`)) n++;
  const D = `:${n}`;
  const log = openSync(`${outDir}/run.log`, 'w');
  const kids = [];
  const killWine = () => {
    const [kc, ka] = useNix ? ['nix', [...NIX, `WINEPREFIX=${prefix}`, 'wineserver', '-k']] : ['wineserver', ['-k']];
    spawnSync(kc, ka, { stdio: 'ignore' });
  };
  const cleanup = () => {
    for (const p of kids) try { process.kill(-p.pid, 'SIGTERM'); } catch {}
    killWine();
  };
  process.once('SIGINT', () => { cleanup(); process.exit(130); });
  process.once('SIGTERM', () => { cleanup(); process.exit(143); });
  process.once('exit', cleanup);

  try {
    const xvfb = spawn('nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', 'LIBGL_DRIVERS_PATH=/usr/lib64/dri', 'LIBGL_ALWAYS_SOFTWARE=1',
      'Xvfb', D, '-screen', '0', '640x480x24', '-nolisten', 'tcp', '+extension', 'GLX', '+iglx'], { detached: true, stdio: ['ignore', log, log] });
    kids.push(xvfb);
    for (let i = 0; i < 100 && !existsSync(`/tmp/.X11-unix/X${n}`); i++) await sleep(100);
    if (!existsSync(`/tmp/.X11-unix/X${n}`)) throw new Error('Xvfb did not start');

    const env = { ...process.env, WINEPREFIX: prefix, WINEDEBUG: '-all', ...SOFT_GPU, DISPLAY: D };
    delete env.WAYLAND_DISPLAY;
    // Kill any stale wineserver for this prefix so Wine binds to our new Xvfb display (as video.mjs does).
    killWine();

    const kv = [`WINEPREFIX=${prefix}`, 'WINEDEBUG=-all', `DISPLAY=${D}`, ...Object.entries(SOFT_GPU).map(([k, v]) => `${k}=${v}`)];
    const [c, a] = useNix ? ['nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', ...kv, 'wine', 'BH2002.exe']] : ['wine', ['BH2002.exe']];
    const game = spawn(c, a, { cwd: copyDir, env, detached: true, stdio: ['ignore', log, log] });
    kids.push(game);

    const xd = (args) => spawnSync(xdo, args, { env, encoding: 'utf8' });
    const grab = (outPng) => {
      const r = spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-video_size', '640x480', '-i', D, '-frames:v', '1', outPng], { stdio: 'inherit' });
      if (r.status !== 0) throw new Error(`ffmpeg grab failed for ${path.basename(outPng)}`);
    };
    const deadline = Date.now() + timeoutS * 1000;
    const probePng = path.join(outDir, 'probe.png');
    try {
      for (let ready = false; !ready;) {
        if (game.exitCode !== null) throw new Error(`BH2002.exe exited (${game.exitCode}) before drawing`);
        if (Date.now() > deadline) throw new Error('BH2002.exe never drew a non-black frame');
        await sleep(500);
        grab(probePng);
        const s = inspectPng(readFileSync(probePng));
        if (!s.uniform && s.mean1000 > 1.5) ready = true;
      }
    } finally {
      rmSync(probePng, { force: true });
    }
    const wins = xd(['search', '--onlyvisible', '--name', '.']).stdout.trim().split('\n').filter(Boolean);
    if (wins.length) xd(['windowfocus', wins.at(-1)]);
    writeSync(log, `getwindowfocus: ${xd(['getwindowfocus']).stdout.trim()}\n`);

    for (const step of MENU_STEPS) {
      if (Date.now() > deadline) throw new Error('timeout during menu capture');
      await sleep(step.waitMs);
      if (step.shot) {
        const outPng = path.join(outDir, step.shot);
        grab(outPng);
        try { assertCapturedPngValid(outPng, step.shot); } catch (e) { writeSync(log, `${e.message}\n`); throw e; }
      }
      if (step.action) {
        if (step.action[0] === 'key') xd(['key', step.action[1]]);
        else if (step.action[0] === 'click') {
          xd(['mousemove', String(step.action[1]), String(step.action[2])]);
          await sleep(100);
          xd(['mousedown', '1']);
          await sleep(50);
          xd(['mouseup', '1']);
        }
      }
    }
    await sleep(3000);
  } finally {
    cleanup();
  }
  console.log(`wrote menu screenshots in ${outDir}`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  main().catch((e) => { console.error(`menu-shots.mjs: ${e.message}`); process.exit(1); });
}
