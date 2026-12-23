#!/usr/bin/env node
// Record what the ORIGINAL BH2.exe / BH2002.exe plays under Wine to a 16-bit 44.1 kHz stereo WAV (compare with tools/trace/audioenv.mjs).
//   node tools/wine-ref/audio-capture.mjs [l1] [title] [--menu-sfx] [--menu-fade] [--l1-trims]   default: l1 title
// Modes (with or without leading --):
//   l1         out/audio/wine-l1.wav (+ .json): Level 1 fire 0..599, idle 600..899
//   title      out/audio/wine-title.wav & wine-title-full.wav (+ .json): intro + 10 s after skip click (AUD-02)
//   menu-sfx   out/audio/wine-menu-sfx.wav (+ .json): Music=0 menu click/hover sequence for entries 2, 0, 3 (AUD-13)
//   menu-fade  out/audio/wine-fade-{final,play,ref}.wav (+ .json): QUIT 3000 ms & title PLAY 500 ms fades and the same music unfaded; a screenshot per step (AUD-14, compare with tools/trace/audiocmp.mjs)
//   l1-trims   out/audio/wine-{l1,soldead,exbig}.wav (+ .json): Soldead2/4 (-5 dB) & ExBig (|z|*-0.15 cB) trims (AUD-15)
// Isolation: a temporary PipeWire/Pulse null sink is created and Wine is pointed at it with PULSE_SINK, so only the game is recorded
// (the desktop keeps playing to the real sink; no user audio setting is changed, the null sink is unloaded on exit).
// Wall clock vs game tick: the probe steps the original as fast as llvmpipe allows, not at 60 Hz, so the WAV time axis is wall clock.
// The json beside each WAV has recorder_start_ms -> game_spawn_ms -> event offsets; align by sound onset or sound.bin ticks.
import { spawn, spawnSync, execFileSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { has, helpOnly, SOFT_GPU } from '../../scripts/lib.mjs';
import { buildInputBin } from '../trace/input.mjs';
import { DEFAULT_SUITE } from '../trace/sound.mjs';

helpOnly(import.meta.url);

const VALID_MODES = ['l1', 'title', 'menu-sfx', 'menu-fade', 'l1-trims'];
const rawArgs = process.argv.slice(2).map((a) => a.replace(/^--/, ''));
for (const m of rawArgs) if (!VALID_MODES.includes(m)) throw new Error(`unknown mode ${m} (${VALID_MODES.join(', ')})`);
const modes = rawArgs.length ? [...new Set(rawArgs)] : ['l1', 'title'];

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const SINK = `obh_ref_${process.pid}`, outDir = path.join(root, 'out/audio');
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
  if (kids.xvfb?.pid) try { process.kill(-kids.xvfb.pid, 'SIGTERM'); } catch {}
  spawnSync('pactl', ['unload-module', modId], { stdio: 'ignore' });
};
process.once('exit', cleanup);
for (const s of ['SIGINT', 'SIGTERM']) process.once(s, () => process.exit(130));

async function startRec(file) {
  rmSync(file, { force: true });
  const p = spawn('parecord', ['-d', `${SINK}.monitor`, '--rate=44100', '--channels=2', '--format=s16le', '--file-format=wav', '--latency-msec=30', file], { stdio: 'ignore' });
  kids.push(p);
  // --latency-msec: the default buffers ~2 s, which made every offset ~2.1 s early in the wav and lost the last 2 s at the stop
  // t0 = the moment the first samples are on disk (parecord needs ~1-2 s to connect; measured: without this wait the wav ran ~1.8 s short)
  for (let i = 0; i < 100 && !(existsSync(file) && readFileSync(file).length > 4000); i++) await sleep(50);
  return { t0: Date.now(), stop: async () => { p.kill('SIGINT'); await new Promise((r) => p.once('exit', r)); kids.splice(kids.indexOf(p), 1); } };
}

const trimWav = (src, dst, ss, dur) => {
  execFileSync('ffmpeg', ['-y', '-loglevel', 'error', '-ss', String(Math.max(0, ss)), '-t', String(dur), '-i', src, '-ar', '44100', '-ac', '2', '-c:a', 'pcm_s16le', dst]);
};

async function probeAudio({ name, run, level, seed, ticks, inputSpec, timeout, extraMeta = {} }) {
  const args = ['tools/bh2-probe/run.mjs', '--level', String(level), '--ticks', String(ticks), '--seed', String(seed), '--run', run, '--timeout', String(timeout)];
  if (inputSpec) {
    const inp = path.join(outDir, `${name}.bh2i`);
    writeFileSync(inp, buildInputBin(inputSpec));
    args.push('--input', inp);
  }
  const out = path.join(outDir, `${name}.wav`);
  const rec = await startRec(out);
  await sleep(500);
  const spawnMs = Date.now();
  const r = spawnSync(process.execPath, args, { cwd: root, env: { ...process.env, PULSE_SINK: SINK }, stdio: 'inherit' });
  const doneMs = Date.now();
  await sleep(500); await rec.stop();
  writeFileSync(out.replace('.wav', '.json'), JSON.stringify({
    recorder_start_ms: rec.t0, game_spawn_ms: spawnMs, game_done_ms: doneMs,
    game_spawn_offset_s: (spawnMs - rec.t0) / 1000, wall_game_s: (doneMs - spawnMs) / 1000,
    level, seed, ticks, ...extraMeta, probe_exit: r.status, sound_bin: `out/trace/${run}/sound.bin`,
  }, null, 1));
  if (r.status !== 0) throw new Error(`probe run ${run} failed (${r.status})`);
}

async function runMenu(outWav, { music = 1 }, fn) {
  const origDir = `${root}/out/wine/game`, copyDir = `${root}/out/trace/menu-copy`;
  rmSync(copyDir, { recursive: true, force: true });
  cpSync(origDir, copyDir, { recursive: true }); rmSync(`${copyDir}/BeachheadIn`, { force: true });
  if (music !== 1) {
    const ini = `${copyDir}/BH2002.ini`;
    writeFileSync(ini, readFileSync(ini, 'utf8').replace(/^Music=.*$/m, `Music=${music ? 1 : 0}`));
  }
  let n = 90; while (existsSync(`/tmp/.X11-unix/X${n}`)) n++;
  const D = `:${n}`, nix = !has('wine'), NIX = ['develop', '--offline', '-c', 'env'];
  const xvfb = spawn('nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', 'LIBGL_DRIVERS_PATH=/usr/lib64/dri', 'LIBGL_ALWAYS_SOFTWARE=1', 'Xvfb', D, '-screen', '0', '640x480x24', '-nolisten', 'tcp', '+extension', 'GLX', '+iglx'], { detached: true, stdio: 'ignore' });
  kids.xvfb = xvfb;
  for (let i = 0; i < 100 && !existsSync(`/tmp/.X11-unix/X${n}`); i++) await sleep(100);
  const env = { ...process.env, WINEPREFIX: prefix, WINEDEBUG: '-all', ...SOFT_GPU, DISPLAY: D, PULSE_SINK: SINK }; delete env.WAYLAND_DISPLAY;
  wineKill(prefix, env);
  const kv = [`WINEPREFIX=${prefix}`, 'WINEDEBUG=-all', `DISPLAY=${D}`, `PULSE_SINK=${SINK}`, ...Object.entries(SOFT_GPU).map(([k, v]) => `${k}=${v}`)];
  const [c, a] = nix ? ['nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', ...kv, 'wine', 'BH2002.exe']] : ['wine', ['BH2002.exe']];
  const rec = await startRec(outWav);
  const spawnMs = Date.now();
  const game = spawn(c, a, { cwd: copyDir, env, detached: true, stdio: 'ignore' });
  kids.push(game);
  try {
    const xdo = spawnSync(nix ? 'nix' : 'which', nix ? [...NIX.slice(0, 2), '-c', 'which', 'xdotool'] : ['xdotool'], { encoding: 'utf8' }).stdout.trim().split('\n').pop();
    const xd = (args) => spawnSync(xdo, args, { env, encoding: 'utf8' });
    const click = async (x, y) => {
      xd(['mousemove', String(x), String(y)]); await sleep(100);
      xd(['mousedown', '1']); await sleep(50); xd(['mouseup', '1']);
      return Date.now();
    };
    const move = (x, y) => { xd(['mousemove', String(x), String(y)]); return Date.now(); };
    const focus = () => {
      const wins = xd(['search', '--onlyvisible', '--name', '.']).stdout.trim().split('\n').filter(Boolean);
      if (wins.length) xd(['windowfocus', wins.at(-1)]);
    };
    await fn({ rec, spawnMs, click, move, focus, display: D });
  } finally {
    try { process.kill(-game.pid, 'SIGTERM'); } catch {}
    try { process.kill(-xvfb.pid, 'SIGTERM'); } catch {}
    kids.xvfb = undefined;
    wineKill(prefix, env);
  }
}

const levelOne = () => probeAudio({
  name: 'wine-l1', run: 'audio-l1', level: 1, seed: 1, ticks: 900, timeout: 300,
  inputSpec: { ticks: 900, events: [{ tick: 0, lbutton: 1, duration: 600 }] },
  extraMeta: { fire_ticks: [0, 600] },
});

async function title() {
  const out = path.join(outDir, 'wine-title.wav');
  await runMenu(out, { music: 1 }, async ({ rec, spawnMs, click }) => {
    await sleep(8000);   // process start + intro (menu-shots clicks at ~3.5 s after the first frame)
    const clickMs = await click(320, 240);
    await sleep(10000);   // title music, 10 s
    const endMs = Date.now();
    await rec.stop();
    const full = out.replace('.wav', '-full.wav');   // whole run (intro music included); wine-title.wav = the 10 s after the skip click
    cpSync(out, full); rmSync(out);
    trimWav(full, out, (clickMs - rec.t0) / 1000, 10);
    writeFileSync(out.replace('.wav', '.json'), JSON.stringify({ recorder_start_ms: rec.t0, game_spawn_ms: spawnMs, skip_click_ms: clickMs, end_ms: endMs, skip_click_offset_s: (clickMs - rec.t0) / 1000, title_window_s: (endMs - clickMs) / 1000, note: 'wine-title.wav = 10 s from the skip click; wine-title-full.wav = whole run from the first recorded samples (game spawned at game_spawn_ms, recorder was already running)' }, null, 1));
  });
}

async function menuSfx() {
  const out = path.join(outDir, 'wine-menu-sfx.wav');
  await runMenu(out, { music: 0 }, async ({ rec, spawnMs, click, move, focus }) => {
    await sleep(8000); focus();
    const ev = [];
    await click(320, 240); await sleep(2000);                  // intro skip (silent)
    await click(505, 448); await sleep(2500);                  // LOAD GAME -> main entrance (title button silent)
    ev.push({ name: 'bar_options', offset_s: (await click(242, 19) - rec.t0) / 1000, entry: 2 });
    await sleep(900);
    ev.push({ name: 'opt_video', offset_s: (await click(318, 211) - rec.t0) / 1000, entry: null });
    await sleep(1200);
    ev.push({ name: 'corner_exit_video', offset_s: (await click(438, 421) - rec.t0) / 1000, entry: 0 });
    await sleep(1500);
    ev.push({ name: 'bar_weapons', offset_s: (await click(219, 461) - rec.t0) / 1000, entry: 2 });
    await sleep(1500);
    ev.push({ name: 'hover_cell1', offset_s: (move(197, 134) - rec.t0) / 1000, entry: 3 });
    await sleep(800);
    ev.push({ name: 'hover_cell2', offset_s: (move(320, 134) - rec.t0) / 1000, entry: 3 });
    await sleep(800);
    ev.push({ name: 'hover_cell3', offset_s: (move(443, 134) - rec.t0) / 1000, entry: 3 });
    await sleep(800);
    ev.push({ name: 'corner_exit_weapons', offset_s: (await click(438, 421) - rec.t0) / 1000, entry: 0 });
    await sleep(1000);
    await rec.stop();
    writeFileSync(out.replace('.wav', '.json'), JSON.stringify({ recorder_start_ms: rec.t0, game_spawn_ms: spawnMs, music: 0, fx: 1, events: ev }, null, 1));
  });
}

async function menuFade() {
  // (320,240) is inside the title's PLAY zone (SPEC-UI-082): it may only be clicked once, to skip the intro.
  const cases = [
    { name: 'wine-fade-ref', postMs: 12000 },
    { name: 'wine-fade-play', postMs: 1500, act: ({ click }) => click(320, 448) },
    { name: 'wine-fade-final', postMs: 6000, act: async ({ click, shot }) => { await click(505, 448); await sleep(3000); shot('main'); return click(473, 19); } },
  ];
  for (const c of cases) {
    const out = path.join(outDir, `${c.name}.wav`);
    await runMenu(out, { music: 1 }, async ({ rec, click, focus, display }) => {
      const shot = (n) => spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-video_size', '640x480', '-i', display, '-frames:v', '1', path.join(outDir, `${c.name}-${n}.png`)]);
      await sleep(5000); focus();
      await click(320, 240); await sleep(2500);   // skip the intro -> title
      shot('title');
      const clickMs = c.act ? await c.act({ click, shot }) : null;
      if (c.act) { await sleep(1500); shot('after'); }
      await sleep(c.postMs - (c.act ? 1500 : 0));
      await rec.stop();
      writeFileSync(out.replace('.wav', '.json'), JSON.stringify({ click_s: clickMs && (clickMs - rec.t0) / 1000 }, null, 1));
    });
  }
}

async function l1Trims() {
  if (!modes.includes('l1')) await levelOne();
  const sol = DEFAULT_SUITE.find((s) => s.run === 'snd-l3-soldead');
  await probeAudio({ name: 'wine-soldead', run: 'audio-soldead', level: sol.level, seed: sol.seed, ticks: sol.ticks, timeout: 450, inputSpec: sol.inputSpec, extraMeta: { target_trims: { Soldead1_3_db: -15, Soldead2_4_db: -5 } } });
  const exb = DEFAULT_SUITE.find((s) => s.run === 'lvl-55-s3');
  await probeAudio({ name: 'wine-exbig', run: 'audio-exbig', level: exb.level, seed: exb.seed, ticks: exb.ticks, timeout: 360, inputSpec: exb.inputSpec, extraMeta: { target_trims: { ExBig_cb_per_z: -0.15 } } });
}

try {
  if (modes.includes('l1')) await levelOne();
  if (modes.includes('title')) await title();
  if (modes.includes('menu-sfx')) await menuSfx();
  if (modes.includes('menu-fade')) await menuFade();
  if (modes.includes('l1-trims')) await l1Trims();
} finally { cleanup(); }
