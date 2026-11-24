#!/usr/bin/env node
// Record VIDEO of the ORIGINAL game (Wine) or OUR game in a private virtual X display (Xvfb + ffmpeg x11grab, ADR-0020).
// Nothing is shown on your desktop and nothing else is captured. Output: out/ref/vid-<time>/ (gitignored).
//   node tools/wine-ref/video.mjs original [--level N] [--width 1024|800] [--fps 60] [--max SECONDS]
//   node tools/wine-ref/video.mjs ours [--size 1024x768] [--fps 60] [--max SECONDS] [-- extra obh args, e.g. --level 2]
//   node tools/wine-ref/video.mjs mark TEXT        append TEXT to the running recording's events.log (timestamped)
// Note: it stops (wineserver -k) any original game running in out/wine/prefix, also one you started by hand.
// Stop: `touch out/ref/STOP` (or Ctrl-C, or --max). Then: rec.mkv (lossless, one frame per DISTINCT image, real timestamps),
// rec.mp4 (preview), frames/NNNNNN.png (every distinct frame), frames.tsv (index, ms since recording start), events.log.
// Frame times come from the wall clock; identical consecutive images are dropped, so the frame list is the game's REAL frame rate.
import { spawn, spawnSync } from 'node:child_process';
import { appendFileSync, openSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { softGpuArgs } from '../../scripts/lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const ref = `${root}/out/ref`, game = `${root}/out/wine/game/BH2Game`, prefix = `${root}/out/wine/prefix`;
const argv = process.argv.slice(2), mode = argv.shift();
const sh = (cmd, args, o = {}) => spawnSync(cmd, args, { encoding: 'utf8', ...o });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

if (mode === 'mark') { // events from another shell: ties a time to what you did ("fired", "tank hit", ...)
  if (!existsSync(`${ref}/CURRENT`)) { console.error('no recording running'); process.exit(1); }
  const t0 = Number(readFileSync(`${ref}/CURRENT`, 'utf8').split('\n')[1]);
  appendFileSync(`${readFileSync(`${ref}/CURRENT`, 'utf8').split('\n')[0]}/events.log`, `${Date.now() - t0}\tmark\t${argv.join(' ')}\n`);
  process.exit(0);
}
if (mode !== 'original' && mode !== 'ours') { console.error('usage: video.mjs original|ours [options] | mark TEXT'); process.exit(2); }
const dd = argv.indexOf('--'), extra = dd < 0 ? [] : argv.splice(dd).slice(1);
const opt = (n, d) => { const i = argv.indexOf(`--${n}`); return i < 0 ? d : argv[i + 1]; };
const fps = Number(opt('fps', 60)), maxS = Number(opt('max', 1800)), level = opt('level', '1');
const [W, H] = mode === 'ours' ? opt('size', '1024x768').split('x').map(Number) : [Number(opt('width', 1024)), Number(opt('width', 1024)) * 3 / 4];
if (!existsSync(`${ref}`)) mkdirSync(ref, { recursive: true });
if (mode === 'original' && !existsSync(`${game}/BH2.exe`)) { console.error('run: node scripts/wine-setup.mjs first'); process.exit(1); }

const dir = `${ref}/vid-${new Date().toISOString().replace(/[:.]/g, '-')}`;
mkdirSync(`${dir}/frames`, { recursive: true });
rmSync(`${ref}/STOP`, { force: true });
// events.log and frames.tsv are both in ms since the START OF RECORDING; events before it show '-'
let rec0 = null;
const log = (m) => appendFileSync(`${dir}/events.log`, `${rec0 === null ? '-' : Date.now() - rec0}\t${m}\n`);
const kids = [];
const out = openSync(`${dir}/game.log`, 'a'); // stdout+stderr of Xvfb and the game, for debugging
const run = (cmd, args, env = {}) => { const p = spawn(cmd, args, { detached: true, stdio: ['ignore', out, out], env: Object.fromEntries(Object.entries({ ...process.env, ...env }).filter(([, v]) => v !== null)) }); kids.push(p); return p; };
const nix = (envs, cmd, args) => ['develop', '--offline', root, '-c', 'env', ...envs, cmd, ...args];
let stopping = false;
const cleanup = () => {
  for (const p of kids) try { process.kill(-p.pid, 'SIGTERM'); } catch {}
  sh('nix', nix([`WINEPREFIX=${prefix}`], 'wineserver', ['-k'])); // our prefix only (Steam/Proton servers are different prefixes)
  rmSync(`${ref}/CURRENT`, { force: true });
};
for (const s of ['SIGINT', 'SIGTERM']) process.on(s, () => { stopping = true; });

// 1. private display. LD_LIBRARY_PATH/LIBGL_DRIVERS_PATH give nix's Xvfb the host Mesa (software GL for GLX); Wine uses EGL and needs no GLX.
let n = 90; while (existsSync(`/tmp/.X11-unix/X${n}`)) n++;
const D = `:${n}`;
run('nix', nix(['LD_LIBRARY_PATH=/usr/lib64', 'LIBGL_DRIVERS_PATH=/usr/lib64/dri', 'LIBGL_ALWAYS_SOFTWARE=1'], 'Xvfb', [D, '-screen', '0', `${W}x${H}x24`, '-nolisten', 'tcp', '+extension', 'GLX', '+iglx']));
for (let i = 0; i < 100 && !existsSync(`/tmp/.X11-unix/X${n}`); i++) await sleep(100);
if (!existsSync(`/tmp/.X11-unix/X${n}`)) { console.error('Xvfb did not start'); cleanup(); process.exit(1); }
log(`xvfb\t${D} ${W}x${H}`);

// 2. the game
const grab = (...a) => sh('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-video_size', `${W}x${H}`, '-i', D, ...a]);
if (mode === 'original') {
  sh('nix', nix([`WINEPREFIX=${prefix}`], 'wineserver', ['-k'])); // a server left from another display would reuse that display
  writeFileSync(`${game}/BeachheadIn`, `${level}\r\n${W}\r\n1\r\n0\r\n1\r\n16\r\n`); // level, width, MouseInvert, MouseMode, Fx, 16 (see STATE.md)
  const p = spawn('nix', nix(['LD_LIBRARY_PATH=/usr/lib64', ...softGpuArgs(), `WINEPREFIX=${prefix}`, 'WINEDEBUG=-all', `DISPLAY=${D}`], 'wine', ['BH2.exe']), { cwd: game, detached: true, stdio: ['ignore', out, out] });
  kids.push(p);
} else {
  run('node', [`${root}/scripts/run.mjs`, '--size', `${W}x${H}`, ...extra], { DISPLAY: D, WAYLAND_DISPLAY: null, LIBGL_ALWAYS_SOFTWARE: '1' });
}
log(`launched\t${mode}`);

// 3. wait for the first non-black frame (Wine + level load takes about a minute with software GL)
const shot = `${dir}/probe.png`;
for (let i = 0; ; i++) {
  if (i > 450 || stopping) { console.error('game never showed a picture'); cleanup(); process.exit(1); }
  await sleep(2000); grab('-frames:v', '1', shot);
  if (Number(sh('magick', [shot, '-format', '%[fx:mean*1000]', 'info:']).stdout) > 1.5) break; // 1.5: a dark night level with only the HUD lit is about 4; the mouse cursor alone is 0.3
}
rmSync(shot); log('first-picture');

// 4. record. mpdecimate with these thresholds drops only bit-identical frames (checked: same count as md5 run-length), pts stay wall-clock.
rec0 = Date.now();
writeFileSync(`${ref}/CURRENT`, `${dir}\n${rec0}\n`);
const ff = spawn('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-framerate', String(fps), '-video_size', `${W}x${H}`, '-use_wallclock_as_timestamps', '1', '-copyts', '-i', D,
  '-vf', 'mpdecimate=hi=1:lo=1:frac=1', '-fps_mode', 'passthrough', '-c:v', 'ffv1', '-level', '3', `${dir}/rec.mkv`], { stdio: ['pipe', 'inherit', 'inherit'] });
log('record-start'); console.log(`recording ${mode} ${W}x${H} @${fps} -> ${dir}  (stop: touch out/ref/STOP)`);
while (!stopping && Date.now() - rec0 < maxS * 1000 && !existsSync(`${ref}/STOP`) && ff.exitCode === null) await sleep(100);
log('record-stop');
ff.stdin.write('q'); await new Promise((r) => ff.on('exit', r));
cleanup();

// 5. outputs: preview mp4, all distinct frames as PNG, frame times
const pts = sh('ffprobe', ['-v', 'error', '-select_streams', 'v', '-show_entries', 'frame=pts_time', '-of', 'csv=p=0', `${dir}/rec.mkv`]).stdout.trim().split('\n').map(Number);
const first = pts[0] ?? 0;
// -copyts keeps the wall-clock (epoch) timestamps, so frame ms and events.log ms share one clock (ms since record-start)
const epoch = first > 1e9;
writeFileSync(`${dir}/frames.tsv`, 'frame\tms\n' + pts.map((t, i) => `${i}\t${Math.round(epoch ? t * 1000 - rec0 : (t - first) * 1000)}`).join('\n') + '\n');
sh('ffmpeg', ['-y', '-loglevel', 'error', '-i', `${dir}/rec.mkv`, '-vf', 'setpts=PTS-STARTPTS', '-fps_mode', 'passthrough', '-c:v', 'libopenh264', '-b:v', '8M', '-pix_fmt', 'yuv420p', `${dir}/rec.mp4`]);
sh('ffmpeg', ['-y', '-loglevel', 'error', '-i', `${dir}/rec.mkv`, '-fps_mode', 'passthrough', '-start_number', '0', `${dir}/frames/%06d.png`]);
const secs = (pts.at(-1) - first) || 1;
console.log(`${pts.length} distinct frames in ${secs.toFixed(1)} s = ${(pts.length / secs).toFixed(1)} fps real; ${dir}`);
