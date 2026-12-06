#!/usr/bin/env node
// Record what the ORIGINAL BH2.exe / BH2002.exe plays under Wine to a 16-bit 44.1 kHz stereo WAV (compare with tools/trace/audioenv.mjs).
//   node tools/wine-ref/audio-capture.mjs [l1] [title]          default: both. Outputs out/audio/wine-l1.wav, out/audio/wine-title.wav (+ .json with offsets)
// Isolation: a temporary PipeWire/Pulse null sink is created and Wine is pointed at it with PULSE_SINK, so only the game is recorded
// (the desktop keeps playing to the real sink; no user audio setting is changed, the null sink is unloaded on exit).
// Level 1 runs through tools/bh2-probe/run.mjs (copy in out/trace/game-copy, never out/wine/game): fire held ticks 0..599, idle until tick 900.
// Wall clock vs game tick: the probe steps the original as fast as llvmpipe allows, not at 60 Hz, so the WAV time axis is wall clock.
// The json beside each WAV has recorder_start_ms -> game_spawn_ms -> probe done; align by the first sound onset, or by sound.bin ticks of the same run.
import { spawn, spawnSync, execFileSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { has, SOFT_GPU } from '../../scripts/lib.mjs';
import { buildInputBin } from '../trace/input.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const SINK = `obh_ref_${process.pid}`, outDir = path.join(root, 'out/audio');
const want = process.argv.slice(2).filter((a) => !a.startsWith('-'));
const modes = want.length ? want : ['l1', 'title'];
for (const m of modes) if (!['l1', 'title'].includes(m)) throw new Error(`unknown mode ${m} (l1, title)`);
mkdirSync(outDir, { recursive: true });

const modId = execFileSync('pactl', ['load-module', 'module-null-sink', `sink_name=${SINK}`, `sink_properties=device.description=${SINK}`, 'rate=44100', 'channels=2'], { encoding: 'utf8' }).trim();
const kids = [];
const wineKill = (prefix, env) => {
  const nix = !has('wine');
  spawnSync(nix ? 'nix' : 'wineserver', nix ? ['develop', '--offline', root, '-c', 'env', `WINEPREFIX=${prefix}`, 'wineserver', '-k'] : ['-k'], { env, stdio: 'ignore' });
};
const prefix = `${root}/out/wine/prefix`;
const cleanup = () => {
  for (const p of kids) try { process.kill(p.pid, 'SIGINT'); } catch {}
  try { process.kill(-kids.xvfb?.pid, 'SIGTERM'); } catch {}
  spawnSync('pactl', ['unload-module', modId], { stdio: 'ignore' });
};
process.once('exit', cleanup);
for (const s of ['SIGINT', 'SIGTERM']) process.once(s, () => process.exit(130));

async function startRec(file) {
  rmSync(file, { force: true });
  const p = spawn('parecord', ['-d', `${SINK}.monitor`, '--rate=44100', '--channels=2', '--format=s16le', '--file-format=wav', file], { stdio: 'ignore' });
  kids.push(p);
  // t0 = the moment the first samples are on disk (parecord needs ~1-2 s to connect; measured: without this wait the wav ran ~1.8 s short)
  for (let i = 0; i < 100 && !(existsSync(file) && readFileSync(file).length > 4000); i++) await sleep(50);
  return { t0: Date.now(), stop: async () => { p.kill('SIGINT'); await new Promise((r) => p.once('exit', r)); kids.splice(kids.indexOf(p), 1); } };
}

async function levelOne() {
  const spec = { ticks: 900, events: [{ tick: 0, lbutton: 1, duration: 600 }] };
  const inp = path.join(outDir, 'wine-l1.bh2i');
  writeFileSync(inp, buildInputBin(spec));
  const out = path.join(outDir, 'wine-l1.wav');
  const rec = await startRec(out);
  await sleep(500);
  const spawnMs = Date.now();
  const r = spawnSync(process.execPath, ['tools/bh2-probe/run.mjs', '--level', '1', '--ticks', '900', '--seed', '1', '--run', 'audio-l1', '--input', inp, '--timeout', '300'],
    { cwd: root, env: { ...process.env, PULSE_SINK: SINK }, stdio: 'inherit' });
  const doneMs = Date.now();
  await sleep(500); await rec.stop();
  writeFileSync(out.replace('.wav', '.json'), JSON.stringify({ recorder_start_ms: rec.t0, game_spawn_ms: spawnMs, game_done_ms: doneMs, game_spawn_offset_s: (spawnMs - rec.t0) / 1000, wall_game_s: (doneMs - spawnMs) / 1000, ticks: 900, fire_ticks: [0, 600], probe_exit: r.status, sound_bin: 'out/trace/audio-l1/sound.bin' }, null, 1));
  if (r.status !== 0) throw new Error(`probe run failed (${r.status})`);
}

async function title() {
  const origDir = `${root}/out/wine/game`, copyDir = `${root}/out/trace/menu-copy`;
  rmSync(copyDir, { recursive: true, force: true });
  cpSync(origDir, copyDir, { recursive: true }); rmSync(`${copyDir}/BeachheadIn`, { force: true });
  let n = 90; while (existsSync(`/tmp/.X11-unix/X${n}`)) n++;
  const D = `:${n}`, nix = !has('wine'), NIX = ['develop', '--offline', '-c', 'env'];
  const xvfb = spawn('nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', 'LIBGL_DRIVERS_PATH=/usr/lib64/dri', 'LIBGL_ALWAYS_SOFTWARE=1', 'Xvfb', D, '-screen', '0', '640x480x24', '-nolisten', 'tcp', '+extension', 'GLX', '+iglx'], { detached: true, stdio: 'ignore' });
  kids.xvfb = xvfb;
  for (let i = 0; i < 100 && !existsSync(`/tmp/.X11-unix/X${n}`); i++) await sleep(100);
  const env = { ...process.env, WINEPREFIX: prefix, WINEDEBUG: '-all', ...SOFT_GPU, DISPLAY: D, PULSE_SINK: SINK }; delete env.WAYLAND_DISPLAY;
  wineKill(prefix, env);
  const kv = [`WINEPREFIX=${prefix}`, 'WINEDEBUG=-all', `DISPLAY=${D}`, `PULSE_SINK=${SINK}`, ...Object.entries(SOFT_GPU).map(([k, v]) => `${k}=${v}`)];
  const [c, a] = nix ? ['nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', ...kv, 'wine', 'BH2002.exe']] : ['wine', ['BH2002.exe']];
  const out = path.join(outDir, 'wine-title.wav');
  const rec = await startRec(out);   // whole run: intro music included; the json says when the click (skip intro) happened
  const spawnMs = Date.now();
  const game = spawn(c, a, { cwd: copyDir, env, detached: true, stdio: 'ignore' });
  kids.push(game);
  try {
    const xdo = spawnSync('nix', [...NIX.slice(0, 2), '-c', 'which', 'xdotool'], { encoding: 'utf8' }).stdout.trim().split('\n').pop();
    await sleep(8000);   // process start + intro (menu-shots clicks at ~3.5 s after the first frame)
    spawnSync(xdo, ['mousemove', '320', '240'], { env }); await sleep(100);
    spawnSync(xdo, ['mousedown', '1'], { env }); await sleep(50); spawnSync(xdo, ['mouseup', '1'], { env });
    const clickMs = Date.now();
    await sleep(10000);   // title music, 10 s
    const endMs = Date.now();
    await rec.stop();
    const full = out.replace('.wav', '-full.wav');   // whole run (intro music included); wine-title.wav = the 10 s after the skip click
    cpSync(out, full); rmSync(out);
    execFileSync('ffmpeg', ['-y', '-loglevel', 'error', '-ss', String((clickMs - rec.t0) / 1000), '-t', '10', '-i', full, '-ar', '44100', '-ac', '2', '-c:a', 'pcm_s16le', out]);
    writeFileSync(out.replace('.wav', '.json'), JSON.stringify({ recorder_start_ms: rec.t0, game_spawn_ms: spawnMs, skip_click_ms: clickMs, end_ms: endMs, skip_click_offset_s: (clickMs - rec.t0) / 1000, title_window_s: (endMs - clickMs) / 1000, note: 'wine-title.wav = 10 s from the skip click; wine-title-full.wav = whole run from the first recorded samples (game spawned at game_spawn_ms, recorder was already running)' }, null, 1));
  } finally {
    try { process.kill(-game.pid, 'SIGTERM'); } catch {}
    wineKill(prefix, env);
  }
}

try {
  if (modes.includes('l1')) await levelOne();
  if (modes.includes('title')) await title();
} finally { cleanup(); }
