// usage: node scripts/re/tga2png.mjs <in.tga> <out.png> -- uncompressed 24/32-bit TGA -> RGBA PNG on a grey checker (for eyeballing art)
import fs from 'node:fs';
import { writePng } from './util.mjs';
const [,, inp, outp] = process.argv;
const b = fs.readFileSync(inp), w = b.readUInt16LE(12), h = b.readUInt16LE(14), bpp = b[16] / 8, top = b[17] & 0x20, o = 18 + b[0];
const out = Buffer.alloc(w * h * 3);
for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
  const s = o + ((top ? y : h - 1 - y) * w + x) * bpp, a = bpp === 4 ? b[s + 3] / 255 : 1, bg = ((x >> 3) + (y >> 3)) & 1 ? 90 : 150, d = (y * w + x) * 3;
  out[d] = b[s + 2] * a + bg * (1 - a); out[d + 1] = b[s + 1] * a + bg * (1 - a); out[d + 2] = b[s] * a + bg * (1 - a);
}
writePng(outp, w, h, out, 3);
