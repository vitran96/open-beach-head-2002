#!/usr/bin/env node
// Measure effect timings in a video.mjs recording (out/ref/vid-<time>/, or "latest"). Frame index and ms come from frames.tsv.
//   frames.mjs info  DIR                         frame count, real fps, frame-interval stats, longest gaps, events
//   frames.mjs at    DIR MS                      index of the frame shown at MS since recording start
//   frames.mjs sheet DIR N M [--cols 6] [--scale 0.5] [--crop WxH+X+Y] [--out out.png]   contact sheet of frames N..M, labelled "#index ms"
//   frames.mjs diff  DIR N M [--crop WxH+X+Y] [--fuzz 3]   per-frame count of changed pixels vs the previous frame (ms, delta ms, pixels);
//                                                          use --crop on the effect's screen box, then read when it starts/ends
//   frames.mjs stat  DIR N M [--crop WxH+X+Y] [--thr 90]   per frame: ms, mean luma 0..1 of the crop, fraction of pixels brighter than thr percent
//                                                          (a flash or light shows up as a jump of both)
import { spawnSync } from 'node:child_process';
import { existsSync, readFileSync, readdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const [cmd, dirArg, ...rest] = process.argv.slice(2);
const opt = (n, d) => { const i = rest.indexOf(`--${n}`); return i < 0 ? d : rest[i + 1]; };
const dir = dirArg === 'latest' ? `${root}/out/ref/` + readdirSync(`${root}/out/ref`).filter((f) => f.startsWith('vid-')).sort().at(-1) : dirArg;
if (!cmd || !dir || !existsSync(`${dir}/frames.tsv`)) { console.error('usage: frames.mjs info|at|sheet|diff|stat DIR|latest ...  (DIR = out/ref/vid-*)'); process.exit(2); }
const ms = readFileSync(`${dir}/frames.tsv`, 'utf8').trim().split('\n').slice(1).map((l) => Number(l.split('\t')[1]));
const png = (i) => `${dir}/frames/${String(i).padStart(6, '0')}.png`;
const [N, M] = [Number(rest[0]), Number(rest[1])];
const range = () => { if (!(N >= 0 && M >= N && M < ms.length)) { console.error(`need 0 <= N <= M < ${ms.length}`); process.exit(2); } return Array.from({ length: M - N + 1 }, (_, k) => N + k); };
const crop = opt('crop', null);
const sh = (c, a) => spawnSync(c, a, { encoding: 'utf8' });

if (cmd === 'info') {
  const dt = ms.slice(1).map((t, i) => t - ms[i]), sorted = [...dt].sort((a, b) => a - b), q = (p) => sorted[Math.floor(p * (sorted.length - 1))];
  console.log(`${ms.length} distinct frames over ${(ms.at(-1) / 1000).toFixed(2)} s = ${(ms.length / (ms.at(-1) / 1000)).toFixed(1)} fps real`);
  console.log(`interval ms: min ${sorted[0]}  median ${q(0.5)}  p90 ${q(0.9)}  max ${sorted.at(-1)}`);
  console.log('longest gaps (frame -> next, ms):', dt.map((d, i) => [d, i]).sort((a, b) => b[0] - a[0]).slice(0, 5).map(([d, i]) => `${i}->${i + 1} ${d}`).join(', '));
  if (existsSync(`${dir}/events.log`)) console.log(readFileSync(`${dir}/events.log`, 'utf8').trim());
} else if (cmd === 'at') {
  const t = Number(rest[0]); let i = 0; while (i + 1 < ms.length && ms[i + 1] <= t) i++;
  console.log(`${i}\t${ms[i]} ms\t${png(i)}`);
} else if (cmd === 'sheet') {
  const idx = range(), scale = Number(opt('scale', 0.5)), out = opt('out', `${dir}/sheet-${N}-${M}.png`);
  const args = [];
  for (const i of idx) args.push('-label', `#${i} ${ms[i]}ms`, ...(crop ? ['(', png(i), '-crop', crop, '+repage', ')'] : [png(i)]));
  const r = sh('magick', ['montage', ...args, '-resize', `${scale * 100}%`, '-tile', `${opt('cols', 6)}x`, '-geometry', '+3+3', '-pointsize', '14', '-background', '#222', '-fill', 'white', out]);
  if (r.status) { console.error(r.stderr); process.exit(1); }
  console.log(out);
} else if (cmd === 'diff') {
  const fuzz = `${opt('fuzz', 3)}%`;
  console.log('frame\tms\tdt\tchanged_px');
  for (const i of range()) {
    if (i === 0) continue;
    const a = crop ? ['(', png(i - 1), '-crop', crop, '+repage', ')', '(', png(i), '-crop', crop, '+repage', ')'] : [png(i - 1), png(i)];
    const r = sh('magick', ['compare', '-fuzz', fuzz, '-metric', 'AE', ...a, 'null:']); // AE goes to stderr, exit 1 when images differ
    console.log(`${i}\t${ms[i]}\t${ms[i] - ms[i - 1]}\t${parseInt(r.stderr, 10)}`);
  }
} else if (cmd === 'stat') {
  const thr = `${opt('thr', 90)}%`;
  console.log('frame\tms\tmean\tbright');
  for (const i of range()) {
    const a = [png(i), ...(crop ? ['-crop', crop, '+repage'] : []), '-colorspace', 'Gray'];
    const m = sh('magick', [...a, '-format', '%[fx:mean]', 'info:']).stdout, b = sh('magick', [...a, '-threshold', thr, '-format', '%[fx:mean]', 'info:']).stdout;
    console.log(`${i}\t${ms[i]}\t${Number(m).toFixed(3)}\t${Number(b).toFixed(3)}`);
  }
} else { console.error(`unknown command ${cmd}`); process.exit(2); }
