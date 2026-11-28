#!/usr/bin/env node
// Capture 640x480 front-end screenshots of original BH2002.exe / bh2.ews under Xvfb + Wine + xdotool.
// Outputs stay in out/ref/menu-*.png (gitignored). Never modifies out/wine/game.
//   node tools/wine-ref/menu-shots.mjs [--out DIR] [--timeout SECONDS]
import { spawn, spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, openSync, rmSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { has, SOFT_GPU } from '../../scripts/lib.mjs';

export const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');

// 640x480 canvas click sequence grounded in spec/ui/frontend.md (SPEC-UI-060, 060b, 070, 071, 082).
export const MENU_STEPS = [
  { name: 'intro-skip', waitMs: 3500, action: ['key', 'Escape'] },
  { name: 'title', waitMs: 1200, shot: 'title.png', action: ['click', 505, 448] },     // LOAD GAME -> entrance + FILE pull-down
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
  const NIX = ['develop', '--offline', root, '-c', 'env'];
  const prefix = `${root}/out/wine/prefix`;
  const xdo = spawnSync(useNix ? 'nix' : 'which', useNix ? ['develop', '--offline', root, '-c', 'which', 'xdotool'] : ['xdotool'], { encoding: 'utf8' }).stdout.trim().split('\n').pop();
  if (!xdo || !xdo.startsWith('/')) throw new Error('xdotool not found');

  let n = 90; while (existsSync(`/tmp/.X11-unix/X${n}`)) n++;
  const D = `:${n}`;
  const log = openSync(`${outDir}/run.log`, 'w');
  const kids = [];
  const cleanup = () => {
    for (const p of kids) try { process.kill(-p.pid, 'SIGTERM'); } catch {}
    const [c, a] = useNix ? ['nix', [...NIX, `WINEPREFIX=${prefix}`, 'wineserver', '-k']] : ['wineserver', ['-k']];
    spawnSync(c, a, { stdio: 'ignore' });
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
    const kv = [`WINEPREFIX=${prefix}`, 'WINEDEBUG=-all', `DISPLAY=${D}`, ...Object.entries(SOFT_GPU).map(([k, v]) => `${k}=${v}`)];
    const [c, a] = useNix ? ['nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', ...kv, 'wine', 'BH2002.exe']] : ['wine', ['BH2002.exe']];
    const game = spawn(c, a, { cwd: copyDir, env, detached: true, stdio: ['ignore', log, log] });
    kids.push(game);

    const xd = (args) => spawnSync(xdo, args, { env, encoding: 'utf8' });
    const deadline = Date.now() + timeoutS * 1000;
    for (const step of MENU_STEPS) {
      if (Date.now() > deadline) throw new Error('timeout during menu capture');
      await sleep(step.waitMs);
      if (step.shot) {
        const outPng = path.join(outDir, step.shot);
        const r = spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-video_size', '640x480', '-i', D, '-frames:v', '1', outPng], { stdio: 'inherit' });
        if (r.status !== 0) throw new Error(`ffmpeg grab failed for ${step.shot}`);
      }
      if (step.action) {
        if (step.action[0] === 'key') xd(['key', step.action[1]]);
        else if (step.action[0] === 'click') xd(['mousemove', String(step.action[1]), String(step.action[2]), 'click', '1']);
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
