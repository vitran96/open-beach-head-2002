#!/usr/bin/env node
// Audio pairs, ours vs the original's WAVs of tools/wine-ref/audio-capture.mjs (AUD-13 menu sounds, AUD-14 fades, AUD-15 trims).
//   node tools/trace/audiocmp.mjs record [menu-sfx] [fades] [trims]    ours -> out/audio/ours-*.wav (+ .json); one game at a time, needs an audio device, run it under the run lock
//   node tools/trace/audiocmp.mjs compare [menu-sfx] [fades] [trims]   prints the numbers of both sides; exit 1 when a pair is outside its limit
// Fades: the gain curve is the faded recording minus an unfaded one of the same music at the same position, so it does not depend on the tune or on the XM player.
// Trims: least-squares gain of the known sample inside the mix (matched filter), so other sounds playing at the same time do not matter much.
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { helpOnly } from '../../scripts/lib.mjs';
import { launch, root } from '../../scripts/ctl-client.mjs';
import { readWav } from './audioenv.mjs';
import { compileInputSchedule } from './input.mjs';
import { DEFAULT_SUITE } from './sound.mjs';
import { ensureAssetDir } from './levels.mjs';

const dir = path.join(root, 'out/audio');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const dB = (x) => 20 * Math.log10(Math.max(x, 1e-9));
const f1 = (x) => x.toFixed(1);

// ---- measuring ----
export function mono(w) {
  const n = Math.floor(w.data.length / (2 * w.ch)), o = new Float32Array(n);
  for (let i = 0; i < n; i++) { let s = 0; for (let c = 0; c < w.ch; c++) s += w.data.readInt16LE((i * w.ch + c) * 2); o[i] = s / w.ch / 32768; }
  return { x: o, rate: w.rate };
}
const rms = (x, a, b) => { let s = 0; const lo = Math.max(0, a), hi = Math.min(x.length, b); for (let i = lo; i < hi; i++) s += x[i] * x[i]; return Math.sqrt(s / Math.max(1, hi - lo)); };

// RMS per hop (ms) of window `win` (ms).
export function env(m, hop = 10, win = 100) {
  const h = m.rate * hop / 1000, w = m.rate * win / 1000, o = [];
  for (let i = 0; i + w <= m.x.length; i += h) o.push(rms(m.x, Math.round(i), Math.round(i + w)));
  return o;
}

// Gain curve of `faded` against `ref` (same music): aligned on the 2 s (`preHops`) before the fade, starting at hop `at`; dB per hop.
export function gainCurve(faded, ref, at, preHops = 200) {
  const a = Math.max(0, at - preHops), n = at - a; let best = { err: Infinity, lag: 0 };
  for (let lag = -a; lag + at <= ref.length; lag++) {
    let e = 0; for (let i = a; i < at && e < best.err * n; i++) e += Math.abs(dB(faded[i] + 1e-4) - dB(ref[i + lag] + 1e-4));
    if (e / n < best.err) best = { err: e / n, lag };
  }
  const curve = [];
  for (let i = at; i < faded.length && i + best.lag < ref.length; i++) curve.push(ref[i + best.lag] > 1e-3 ? dB(faded[i]) - dB(ref[i + best.lag]) : NaN);
  return { ...best, curve };
}

// 11 / 22 kHz 8-bit mono sample -> float at `rate` (linear).
export function template(file, rate) {
  const b = readFileSync(file); let o = 12, sr = 0, d;
  for (; o + 8 <= b.length; o += 8 + b.readUInt32LE(o + 4) + (b.readUInt32LE(o + 4) & 1)) {
    const id = b.toString('latin1', o, o + 4);
    if (id === 'fmt ') { sr = b.readUInt32LE(o + 12); if (b.readUInt16LE(o + 22) !== 8 || b.readUInt16LE(o + 10) !== 1) throw new Error(`${file}: only 8-bit mono`); }
    if (id === 'data') { d = b.subarray(o + 8, o + 8 + b.readUInt32LE(o + 4)); break; }
  }
  const n = Math.floor((d.length - 1) * rate / sr), t = new Float32Array(n);
  for (let i = 0; i < n; i++) { const p = i * sr / rate, k = Math.floor(p), f = p - k; t[i] = ((d[k] * (1 - f) + d[k + 1] * f) - 128) / 128; }
  return t;
}

// Best match of sample t in x[lo, hi): { at (sample), gain (linear), r (correlation) }. Coarse on every 4th sample, then exact.
export function findSample(x, t, lo = 0, hi = x.length) {
  let tt = 0; for (const v of t) tt += v * v;
  const dot = (o, step) => { let s = 0; const n = Math.min(t.length, x.length - o); for (let i = 0; i < n; i += step) s += x[o + i] * t[i]; return s * step; };
  let best = -Infinity, at = lo;
  for (let o = lo; o < Math.min(hi, x.length - t.length / 2); o += 2) { const s = dot(o, 4); if (s > best) { best = s; at = o; } }
  best = -Infinity; let fine = at;
  for (let o = Math.max(0, at - 6); o <= at + 6; o++) { const s = dot(o, 1); if (s > best) { best = s; fine = o; } }
  let xx = 0; for (let i = 0; i < t.length && fine + i < x.length; i++) xx += x[fine + i] ** 2;
  return { at: fine, gain: best / tt, r: best / Math.sqrt(tt * xx) };
}

// Bursts separated by >= gap ms below `floor`: { start (s), len (s), peak (dB of the loudest 20 ms), energy (dB) }.
export function bursts(m, floor = -60, gapMs = 250) {
  const e = env(m, 10, 20), out = []; let cur = null, quiet = 0;
  e.forEach((v, i) => {
    if (dB(v) > floor) { cur ??= { i, last: i, peak: 0, en: 0 }; cur.last = i; cur.peak = Math.max(cur.peak, v); cur.en += v * v * 0.01; quiet = 0; } else if (cur && ++quiet * 10 >= gapMs) { out.push(cur); cur = null; quiet = 0; }
  });
  if (cur) out.push(cur);
  return out.map((b) => ({ start: b.i / 100, len: (b.last - b.i + 1) / 100, peak: dB(b.peak), energy: 10 * Math.log10(b.en) }));
}

// ---- recording ours ----
const TITLE_LOAD = [505, 448], TITLE_PLAY = [320, 448], QUIT = [473, 19];
async function withUi(ini, fn) {
  const cfgDir = mkdtempSync(path.join(os.tmpdir(), 'obh-aud-'));
  if (ini) writeFileSync(path.join(cfgDir, 'obh.ini'), ini);
  const g = await launch({ ui: true, size: '640x480', cfgDir, sock: `out/ctl/aud-${process.pid}.sock`, logFile: 'out/audio/ours-game.log' });
  const call = async (c, a) => { const r = await g.call(c, a); if (!r.ok) throw new Error(`${c}: ${r.error}`); return r; };
  const click = async ([x, y]) => { await call('mouse', { x, y, action: 'press' }); const t = Date.now(); return t; };
  const waitUi = async (ok, what) => { for (let i = 0; i < 200; i++) { const u = (await call('state')).ui; if (ok(u)) return; await sleep(50); } throw new Error(`front-end never reached ${what}`); };
  try { await call('pause', { on: false }); await fn({ call, click, waitUi }); } finally { await g.call('quit', {}, 3000).catch(() => {}); g.close(); g.kill(); rmSync(cfgDir, { recursive: true, force: true }); }
}
const save = (name, o) => writeFileSync(path.join(dir, `${name}.json`), JSON.stringify(o, null, 1));
const rec = async (call, name) => { rmSync(path.join(dir, `${name}.wav`), { force: true }); await call('audio_record_start', { path: `out/audio/${name}.wav` }); return Date.now(); };

async function recordMenuSfx() {   // the same clicks as audio-capture.mjs menu-sfx
  await withUi('[SETTINGS]\nMusic=0\nFx=1\n', async ({ call, click, waitUi }) => {
    await call('ui', { screen: 'main' }); await sleep(300);
    const t0 = await rec(call, 'ours-menu-sfx'); await sleep(500); const events = [];
    const ev = async (name, entry, p, ms, hover) => { const at = hover ? (await call('mouse', { x: p[0], y: p[1], action: 'move' }), Date.now()) : await click(p); events.push({ name, entry, offset_s: (at - t0) / 1000 }); await sleep(ms); };
    await ev('bar_options', 2, [242, 19], 900); await ev('opt_video', null, [318, 211], 1200); await waitUi((u) => u.screen === 'video', 'video');
    await ev('corner_exit_video', 0, [438, 421], 1500); await ev('bar_weapons', 2, [219, 461], 1500); await waitUi((u) => u.screen === 'vehlist', 'vehlist');
    for (const [i, x] of [197, 320, 443].entries()) await ev(`hover_cell${i + 1}`, 3, [x, 134], 800, true);
    await ev('corner_exit_weapons', 0, [438, 421], 1000);
    await call('audio_record_stop'); save('ours-menu-sfx', { events });
  });
}
async function recordFades() {
  const run = (name, secs, act) => withUi(null, async ({ call, click, waitUi }) => {
    await call('ui', { screen: 'title' }); const t0 = await rec(call, name); let clickS = null;
    if (act) { await sleep(2500); clickS = (await act({ click, waitUi }) - t0) / 1000; }
    await sleep(secs * 1000); await call('audio_record_stop'); save(name, { click_s: clickS });
  });
  await run('ours-fade-ref', 14);
  await run('ours-fade-play', 1.2, ({ click }) => click(TITLE_PLAY));
  await run('ours-fade-final', 2.8, async ({ click, waitUi }) => { await click(TITLE_LOAD); await waitUi((u) => u.screen === 'main' && u.trans === 0, 'main'); await sleep(1000); const t = await click(QUIT); await waitUi((u) => u.screen === 'final', 'final'); return t; });   // stops just before the card ends: then the game quits by itself
}
const TRIMS = [
  { name: 'soldead', run: 'snd-l3-soldead', from: 1570, to: 1698, samples: ['Soldead2.wav', 'Soldead4.wav'] },
  { name: 'exbig', run: 'lvl-55-s3', from: 745, to: 900, samples: ['ExBig.wav'] },
];
async function recordTrims() {   // fast to `from`, then real time: the mix runs on the device clock
  const old = process.env.BH_ASSET_DIR; process.env.BH_ASSET_DIR = path.resolve(ensureAssetDir());
  try {
    for (const T of TRIMS) {
      const s = DEFAULT_SUITE.find((q) => q.run === T.run), { fireTicks, aimAtTick } = compileInputSchedule(s.ticks, s.inputSpec, { tickOffset: -1 });
      const g = await launch({ level: s.level, seed: s.seed, sock: `out/ctl/aud-${process.pid}.sock`, logFile: 'out/audio/ours-game.log' });
      const call = async (c, a) => { const r = await g.call(c, a); if (!r.ok) throw new Error(`${c}: ${r.error}`); return r; };
      try {
        await call('pause', { on: true }); await call('level', { n: s.level, seed: s.seed });
        let t0 = 0;
        for (let t = 0; t < T.to; t++) {
          if (t === T.from) { t0 = await rec(call, `ours-${T.name}`); }
          const inp = { ticks: 1 }; if (fireTicks.has(t)) inp['game.fire'] = true;
          const a = aimAtTick.get(t), p = aimAtTick.get(t - 1); if (a || p) { inp['game.aim_x'] = a?.dx ?? 0; inp['game.aim_y'] = a?.dy ?? 0; }
          if (Object.keys(inp).length > 1) await call('input', inp);
          await call('step', { n: 1 });
          if (t >= T.from) { const due = t0 + (t - T.from + 1) * 1000 / 60 - Date.now(); if (due > 0) await sleep(due); }
        }
        await sleep(300); await call('audio_record_stop');
        const evs = (await call('events', { since: T.from })).events.filter((e) => /soldead|crash/.test(e.type));
        save(`ours-${T.name}`, { level: s.level, seed: s.seed, from: T.from, events: evs });
      } finally { await g.call('quit', {}, 3000).catch(() => {}); g.close(); g.kill(); }
    }
  } finally { if (old === undefined) delete process.env.BH_ASSET_DIR; else process.env.BH_ASSET_DIR = old; }
}

// ---- comparing ----
const load = (n) => mono(readWav(path.join(dir, `${n}.wav`)));
const meta = (n) => JSON.parse(readFileSync(path.join(dir, `${n}.json`), 'utf8'));
function compareMenuSfx() {   // each sound: length and level, entry by entry
  const side = (who) => bursts(load(`${who}-menu-sfx`)), W = side('wine'), O = side('ours'), want = meta('ours-menu-sfx').events.filter((e) => e.entry !== null);
  console.log(`menu-sfx: ${want.length} sounds expected, original ${W.length}, ours ${O.length}`);
  let ok = W.length === want.length && O.length === want.length;
  want.forEach((e, i) => {
    const w = W[i], o = O[i]; if (!w || !o) return;
    const d = o.energy - w.energy, pass = Math.abs(d) <= 1.5; ok &&= pass;
    console.log(`  ${e.name.padEnd(20)} entry ${e.entry}: energy orig ${f1(w.energy)} ours ${f1(o.energy)} (${f1(d)} dB), peak ${f1(w.peak)} / ${f1(o.peak)}, length ${w.len.toFixed(2)} / ${o.len.toFixed(2)} s ${pass ? 'ok' : 'DIFF'}`);
  });
  return ok;
}
const model = (mode, ms) => dB(Math.max(0, 64 - Math.trunc(ms / (mode === 'play' ? 10 : 50))) / 64);
export function fadeStart(curve, mode) {   // hop where the curve best fits the byte formula; error = mean |dB| over the part above -20 dB
  let best = { err: Infinity };
  const N = mode === 'play' ? 35 : 240;   // not to the end: the original's buffer lags the volume by ~0.1 s and is cut with the last part unheard
  for (let s = 0; s + N < curve.length; s++) {
    let e = 0, n = 0;
    for (let i = 0; i < N; i++) { const m = model(mode, i * 10 + 50), c = curve[s + i]; if (m < -20 || Number.isNaN(c)) continue; e += Math.abs(c - m); n++; }   // +50: middle of the 100 ms window
    if (n > N / 2 && e / n < best.err) best = { err: e / n, s };
  }
  return best;
}
export function levelDiff(a, b, n = 1000) {   // mean dB of b minus a, same tune, where the two envelopes correlate best
  const mean = (v) => v.reduce((p, c) => p + c, 0) / v.length, D = (v) => v.map((x) => dB(x + 1e-5)); let best = { r: -2 };
  const A = D(a), B = D(b.slice(0, n)), mb = mean(B), bb = B.reduce((p, c) => p + (c - mb) ** 2, 0);
  for (let l = 0; l + B.length <= A.length; l++) {
    const w = A.slice(l, l + B.length), ma = mean(w); let s = 0, aa = 0; for (let i = 0; i < w.length; i++) { s += (w[i] - ma) * (B[i] - mb); aa += (w[i] - ma) ** 2; }
    const r = s / Math.sqrt(aa * bb); if (r > best.r) best = { r, diff: mb - ma };
  }
  return best;
}
function compareFades() {
  const lv = levelDiff(env(load('wine-fade-ref')), env(load('ours-fade-ref')), 800); let ok = Math.abs(lv.diff) <= 1.5 && lv.r > 0.9;
  console.log(`menu music level: ours ${f1(lv.diff)} dB against the original (r ${lv.r.toFixed(2)}) ${ok ? 'ok' : 'DIFF'}`);
  for (const mode of ['play', 'final']) for (const who of ['wine', 'ours']) {
    const at = Math.round(meta(`${who}-fade-${mode}`).click_s * 100) - 20, c = gainCurve(env(load(`${who}-fade-${mode}`)), env(load(`${who}-fade-ref`)), at);
    const b = fadeStart(c.curve, mode), pass = b.err <= 1.5 && c.err <= 1.5; ok &&= pass;
    const step = mode === 'play' ? 10 : 50, pts = b.s === undefined ? '' : Array.from({ length: 7 }, (_, i) => `${i * step * 10}ms ${f1(c.curve[b.s + i * step] ?? NaN)}(${f1(model(mode, i * step * 10 + 50))})`).join('  ');
    console.log(`fade-${mode} ${who}: aligned on the unfaded music within ${c.err.toFixed(2)} dB; fade starts ${b.s === undefined ? '?' : ((b.s - 20) / 100).toFixed(2)} s after the click, mean error vs formula ${b.err.toFixed(2)} dB ${pass ? 'ok' : 'DIFF'}\n    gain dB (formula): ${pts}`);
  }
  return ok;
}
function compareTrims() {
  let ok = true;
  for (const T of TRIMS) for (const s of T.samples) {
    const r = {}; for (const who of ['wine', 'ours']) { const m = load(`${who}-${T.name}`); r[who] = findSample(m.x, template(path.join(root, 'out/assets/BH2Game', s), m.rate)); }
    const d = dB(r.ours.gain) - dB(r.wine.gain), pass = Math.abs(d) <= 1.5 && r.wine.r > 0.1 && r.ours.r > 0.1; ok &&= pass;
    console.log(`${s}: gain in the mix orig ${f1(dB(r.wine.gain))} dB (r ${r.wine.r.toFixed(2)}, t ${(r.wine.at / 44100).toFixed(2)} s), ours ${f1(dB(r.ours.gain))} dB (r ${r.ours.r.toFixed(2)}, t ${(r.ours.at / 44100).toFixed(2)} s), diff ${f1(d)} dB ${pass ? 'ok' : 'DIFF'}`);
  }
  return ok;
}

const MODES = { 'menu-sfx': [recordMenuSfx, compareMenuSfx], fades: [recordFades, compareFades], trims: [recordTrims, compareTrims] };
if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  helpOnly(import.meta.url);
  const [what, ...names] = process.argv.slice(2), modes = names.length ? names : Object.keys(MODES);
  if (!['record', 'compare'].includes(what) || modes.some((m) => !MODES[m])) { console.error('usage: audiocmp.mjs record|compare [menu-sfx] [fades] [trims]'); process.exit(2); }
  mkdirSync(dir, { recursive: true }); let ok = true;
  for (const m of modes) { if (what === 'record') await MODES[m][0](); else ok = MODES[m][1]() && ok; }
  process.exit(ok ? 0 : 1);
}
