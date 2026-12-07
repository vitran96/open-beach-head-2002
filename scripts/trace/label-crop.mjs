#!/usr/bin/env node
// Crop one box from two PNGs and compare luma per pixel (label-glyph analysis).
import { readFileSync } from 'node:fs';
import { parseArgs } from 'node:util';
import { fileURLToPath } from 'node:url';
import { decodePng } from '../png.mjs';

const USAGE = `usage: node scripts/trace/label-crop.mjs --ours A.png --orig B.png --box x,y,w,h
  Crops the same box from both 8-bit PNGs, luma = 0.299R+0.587G+0.114B.
  Prints max, top-40 mean, mean of pixels > 100, border background median,
  best integer shift and ours/orig ratio quantiles.
  shift: ours(x,y) ~ orig(x+dx,y+dy) (interior of the box, margin 2, needs w,h >= 5).
  --help  show this text.`;

const mean = (a) => (a.length ? a.reduce((s, v) => s + v, 0) / a.length : null);

// --box must be exactly four non-negative integers x,y,w,h
export function parseBox(s) {
  const parts = String(s ?? '').split(',');
  if (parts.length !== 4 || !parts.every((p) => /^\d+$/.test(p))) throw new Error(`--box must be exactly four integers x,y,w,h (got "${s}")`);
  return parts.map(Number);
}

// row-major luma of box (x,y,w,h) from a decoded PNG
export function cropLuma(img, x, y, w, h) {
  if (x < 0 || y < 0 || x + w > img.w || y + h > img.h) throw new Error(`box ${x},${y},${w},${h} outside ${img.w}x${img.h}`);
  const out = [];
  for (let j = 0; j < h; j++)
    for (let i = 0; i < w; i++) {
      const o = ((y + j) * img.w + x + i) * img.bpp, d = img.data;
      out.push(Math.round(0.299 * d[o] + 0.587 * d[o + 1] + 0.114 * d[o + 2]));
    }
  return out;
}

export function stats(px) {
  const sorted = [...px].sort((a, b) => b - a);
  const bright = px.filter((v) => v > 100);
  return { max: sorted[0], top40: mean(sorted.slice(0, 40)), brightMean: mean(bright), brightCount: bright.length };
}

export function borderMedian(px, w, h) {
  const b = [];
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) if (i === 0 || j === 0 || i === w - 1 || j === h - 1) b.push(px[j * w + i]);
  return b.sort((p, q) => p - q)[b.length >> 1];
}

// best integer shift (dx,dy) so that ours(x,y) ~ orig(x+dx,y+dy), over the interior (margin 2)
export function bestShift(ours, orig, w, h, range = 2) {
  if (w < 5 || h < 5) throw new Error(`bestShift needs a box of at least 5x5 (got ${w}x${h})`);
  let best = null;
  for (let dy = -range; dy <= range; dy++)
    for (let dx = -range; dx <= range; dx++) {
      let err = 0, n = 0;
      for (let j = 2; j < h - 2; j++)
        for (let i = 2; i < w - 2; i++) { err += Math.abs(ours[j * w + i] - orig[(j + dy) * w + i + dx]); n++; }
      const e = err / n;
      if (!best || e < best.err) best = { dx, dy, err: e };
    }
  return best;
}

// ours/orig per pixel where orig > 0, ascending
export function ratios(ours, orig) {
  const r = [];
  for (let i = 0; i < orig.length; i++) if (orig[i] > 0) r.push(ours[i] / orig[i]);
  return r.sort((a, b) => a - b);
}

const q = (a, p) => a[Math.min(a.length - 1, Math.floor(p * a.length))];

// report lines for two cropped luma arrays of one w x h box
export function report(A, B, w, h) {
  const sa = stats(A), sb = stats(B), r = ratios(A, B), s = bestShift(A, B, w, h);
  const lines = [
    `            ours      orig`,
    `max         ${sa.max}`.padEnd(24) + sb.max,
    `top40 mean  ${sa.top40.toFixed(1)}`.padEnd(24) + sb.top40.toFixed(1),
    `mean >100   ${sa.brightMean?.toFixed(1)} (n=${sa.brightCount})`.padEnd(24) + `${sb.brightMean?.toFixed(1)} (n=${sb.brightCount})`,
    `border med  ${borderMedian(A, w, h)}`.padEnd(24) + borderMedian(B, w, h),
    `shift: ours(x,y) ~ orig(x+${s.dx},y+${s.dy}) mean|err| ${s.err.toFixed(2)}`,
  ];
  if (r.length) lines.push(`ratio ours/orig n=${r.length} p10 ${q(r, 0.1).toFixed(3)} p50 ${q(r, 0.5).toFixed(3)} p90 ${q(r, 0.9).toFixed(3)} max ${r.at(-1).toFixed(3)}`);
  else lines.push('ratio ours/orig n=0 (orig is all black in the box)');
  return lines;
}

function main(argv) {
  const { values } = parseArgs({ args: argv, options: {
    ours: { type: 'string' }, orig: { type: 'string' }, box: { type: 'string' }, help: { type: 'boolean', default: false } } });
  if (values.help || !values.ours || !values.orig || !values.box) return console.log(USAGE);
  const [x, y, w, h] = parseBox(values.box);
  const A = cropLuma(decodePng(readFileSync(values.ours)), x, y, w, h);
  const B = cropLuma(decodePng(readFileSync(values.orig)), x, y, w, h);
  console.log(`box x${x} y${y} ${w}x${h}`);
  for (const line of report(A, B, w, h)) console.log(line);
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  try { main(process.argv.slice(2)); } catch (e) { console.error(e.message); process.exitCode = 2; }
}
