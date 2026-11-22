#!/usr/bin/env node
// Usage: node scripts/re/map_preview.mjs <file> <w> <h> <outdir>
//   -> <outdir>/<stem>.png (gray), <stem>_color.png (false colour), <stem>_hist.tsv
import { readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { writePng } from './pnglib.mjs';

const [f, W, H, out] = process.argv.slice(2), w = Number(W), h = Number(H);
const d = readFileSync(f);
if (d.length !== w * h) throw new Error(`size ${d.length} != ${w * h}`);
const stem = path.parse(f).name;
writePng(`${out}/${stem}.png`, w, h, d, 1);
const pal = Buffer.from(Array.from({ length: 256 }, (_, v) => [((v * 97) & 255) | 64, (v * 57 + 80) & 255, (v * 151 + 30) & 255]).flat());
const col = Buffer.alloc(w * h * 3), c = new Array(256).fill(0);
for (let i = 0; i < d.length; i++) { pal.copy(col, i * 3, d[i] * 3, d[i] * 3 + 3); c[d[i]]++; }
writePng(`${out}/${stem}_color.png`, w, h, col, 3);
const keys = c.flatMap((n, k) => (n ? [k] : []));
writeFileSync(`${out}/${stem}_hist.tsv`, 'value\tcount\n' + keys.map((k) => `${k}\t${c[k]}\n`).join(''));
console.log(stem, 'distinct', keys.length, 'min', keys[0], 'max', keys.at(-1));
