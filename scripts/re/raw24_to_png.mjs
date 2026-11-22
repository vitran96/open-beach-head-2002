#!/usr/bin/env node
// Usage: node scripts/re/raw24_to_png.mjs <in> <w> <h> <out.png> [--order rgb|bgr] [--flip]
//        node scripts/re/raw24_to_png.mjs --check <dir>   # size == W*H*3 for every t24/r24 (name rule, else 256x256)
import { readdirSync, readFileSync, statSync } from 'node:fs';
import { writePng } from './pnglib.mjs';

const argv = process.argv.slice(2);
const dims = (name) => { // "Boxes128.x128" is a typo-name for 128x128
  const ms = [...name.matchAll(/(\d+)\.?[xX](\d+)/g)];
  return ms.length ? [Number(ms.at(-1)[1]), Number(ms.at(-1)[2])] : [256, 256];
};
if (argv[0] === '--check') {
  let bad = 0;
  for (const f of readdirSync(argv[1]).sort()) {
    if (!/\.(t24|r24)$/i.test(f)) continue;
    const [w, h] = dims(f), sz = statSync(`${argv[1]}/${f}`).size, ok = sz === w * h * 3;
    bad += !ok;
    console.log(f, w, h, sz, ok ? 'OK' : `MISMATCH ${(sz / 3 / w).toFixed(3)}`);
  }
  console.log('mismatches:', bad);
  process.exit(0);
}
const a = argv.filter((x, i) => !x.startsWith('--') && argv[i - 1] !== '--order');
const [src, w, h, out] = [a[0], Number(a[1]), Number(a[2]), a[3]];
const order = argv.includes('--order') ? argv[argv.indexOf('--order') + 1] : 'rgb';
let d = Buffer.from(readFileSync(src).subarray(0, w * h * 3));
if (order === 'bgr') for (let i = 0; i + 2 < d.length; i += 3) [d[i], d[i + 2]] = [d[i + 2], d[i]];
if (argv.includes('--flip')) {
  const f = Buffer.alloc(d.length);
  for (let y = 0; y < h; y++) d.copy(f, y * w * 3, (h - 1 - y) * w * 3, (h - y) * w * 3);
  d = f;
}
writePng(out, w, h, d, 3);
