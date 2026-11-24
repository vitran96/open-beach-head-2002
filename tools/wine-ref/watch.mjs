#!/usr/bin/env node
// Record the ORIGINAL game while a person plays it on the real desktop (niri/Wayland), level after level.
// Each level: write BeachheadIn, start the game under Wine, record ONLY the game window region with wf-recorder, wait until
// the game exits (the player closes it, Esc ends a run), stop the recorder, go to the next level.
//   node tools/wine-ref/watch.mjs 2 3 7 [--fps 60] [--width 1024]
// Output: out/ref/watch-<time>/L<NN>/{rec.mkv, events.log, game.log} (gitignored). Frames later: ffmpeg or frames.mjs.
// The original needs software GL and the X11 driver (XWayland); with the real GPU/Wayland driver its window stays black.
// Limit: the region is the game area (top-left of the niri window) on the active workspace; keep it visible, not overlapped, and do not scroll the workspace while recording.
import { execFileSync, spawn } from 'node:child_process';
import { appendFileSync, mkdirSync, openSync, rmSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { softGpuArgs } from '../../scripts/lib.mjs';
import { setTimeout as sleep } from 'node:timers/promises';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i < 0 ? d : args.splice(i, 2)[1]; };
const fps = opt('--fps', '60'), width = Number(opt('--width', '1024'));
const levels = args.map(Number).filter(Number.isInteger);
if (!levels.length) { console.error('usage: watch.mjs LEVEL... [--fps N] [--width 1024|800]'); process.exit(1); }
const game = `${root}/out/wine/game/BH2Game`, prefix = `${root}/out/wine/prefix`;
const base = `${root}/out/ref/watch-${new Date().toISOString().replace(/[:.]/g, '-')}`;
const nix = (envs, cmd, a) => ['develop', '--offline', root, '-c', 'env', ...envs, cmd, ...a];
const gameWindow = () => {
  try { return JSON.parse(execFileSync('niri', ['msg', '--json', 'windows'], { encoding: 'utf8' })).find((w) => /bh2/i.test(w.app_id ?? '') ); } catch { return null; }
};

for (const level of levels) {
  const dir = `${base}/L${String(level).padStart(2, '0')}`; mkdirSync(dir, { recursive: true });
  const t0 = Date.now(), log = (m) => appendFileSync(`${dir}/events.log`, `${Date.now() - t0}\t${m}\n`);
  try { execFileSync('nix', nix([`WINEPREFIX=${prefix}`], 'wineserver', ['-k']), { stdio: 'ignore' }); } catch {} // our prefix only; exits 1 when none runs
  writeFileSync(`${game}/BeachheadIn`, `${level}\r\n${width}\r\n1\r\n0\r\n1\r\n16\r\n`);
  console.log(`\n=== Level ${level}: starting the game. Play, then close it (Esc / window close) to go on.`);
  const out = openSync(`${dir}/game.log`, 'a');
  const wine = spawn('nix', nix(['LD_LIBRARY_PATH=/usr/lib64', ...softGpuArgs(), 'WAYLAND_DISPLAY=', `WINEPREFIX=${prefix}`, 'WINEDEBUG=-all'], 'wine', ['BH2.exe']), { cwd: game, stdio: ['ignore', out, out] });
  let exited = false; wine.on('exit', () => { exited = true; });
  log('launched');
  // niri opens the window floating 1024x768 and centred (user rule for BH2.exe), then the game goes fullscreen (0,0, e.g. 1920x1080) when the level starts, while the game keeps
  // drawing width x width*3/4 in the top-left corner. So follow the window: when its geometry changes, start a new segment with the
  // new region; segments are joined into rec.mkv at the end.
  const W = width, H = width * 3 / 4;
  const regionOf = (c) => {
    // a focused window with no tile position is fullscreen (niri reports none): it sits at 0,0 of the output
    if (!c.layout.tile_pos_in_workspace_view && !c.is_focused) return null;
    const [x, y] = c.layout.tile_pos_in_workspace_view ?? [0, 0], [ww, wh] = c.layout.window_size, [ox, oy] = c.layout.window_offset_in_tile ?? [0, 0];
    return `${Math.round(x + ox)},${Math.round(y + oy)} ${Math.min(W, ww)}x${Math.min(H, wh)}`;
  };
  const segs = []; let rec = null, region = null, pending = null;
  const stopRec = async () => { if (!rec) return; rec.kill('SIGINT'); await new Promise((r) => rec.on('exit', r)); rec = null; };
  while (!exited) {
    await sleep(300);
    const c = gameWindow(), r = c && regionOf(c);
    if (!r || r === region) { pending = null; continue; }
    if (r !== pending) { pending = r; continue; } // wait for two equal reads: the window is still moving
    await stopRec(); region = r;
    const f = `${dir}/seg${segs.length}.mkv`; segs.push(f);
    // mjpeg: intra-frame, light on the CPU and the disk (the Fedora ffmpeg has no libx264)
    rec = spawn('nix', nix([], 'wf-recorder', ['-g', region, '-r', fps, '-c', 'mjpeg', '-p', 'qmin=1', '-p', 'qmax=3', '-f', f]), { stdio: ['ignore', out, out] });
    log(`record-start ${region}`); console.log(`recording ${region} -> ${f}`);
  }
  log('game-exit'); await stopRec(); log('record-stop');
  if (segs.length) { // join the segments (same codec and size) into rec.mkv
    writeFileSync(`${dir}/segs.txt`, segs.map((f) => `file '${f}'`).join('\n'));
    execFileSync('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'concat', '-safe', '0', '-i', `${dir}/segs.txt`, '-c', 'copy', `${dir}/rec.mkv`]);
    for (const f of segs) rmSync(f);
  } else console.log('no game window found, nothing recorded');
  console.log(`level ${level} done`); await sleep(3000);
}
console.log(`\nall done: ${base}`);
