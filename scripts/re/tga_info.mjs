#!/usr/bin/env node
// Usage: node scripts/re/tga_info.mjs <root...>  -> TSV: path,w,h,bpp,type,origin,alpha_bits,footer
//        node scripts/re/tga_info.mjs --png <in.tga> <out.png>  (uncompressed/RLE 24/32 bpp -> PNG)
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { writePng } from './pnglib.mjs';
import { walkFiles } from './util.mjs';

export function hdr(b) {
  const desc = b[17];
  return { idlen: b[0], cmap: b[1], type: b[2], cmlen: b.readUInt16LE(5), cmbits: b[7], w: b.readUInt16LE(12), h: b.readUInt16LE(14),
    bpp: b[16], alpha: desc & 15, top: !!(desc & 32),
    footer: b.length > 44 && b.subarray(-18).equals(Buffer.from('TRUEVISION-XFILE.\0', 'latin1')) };
}

/** -> {w,h,n,px} RGB(A) top-down. Only types 2/10 with 24/32 bpp; shortcut: no colour-mapped/gray TGAs. */
export function decode(b) {
  const t = hdr(b), { w, h } = t, n = t.bpp / 8 | 0;
  if (![2, 10].includes(t.type) || ![3, 4].includes(n)) throw new Error(`unsupported TGA ${JSON.stringify(t)}`);
  let p = 18 + t.idlen + t.cmlen * ((t.cmbits + 7) >> 3), px;
  if (t.type === 2) px = Buffer.from(b.subarray(p, p + w * h * n));
  else {
    px = Buffer.alloc(w * h * n); let o = 0;
    while (o < px.length) {
      const c = b[p++];
      if (c & 128) { for (let k = 0; k <= (c & 127) && o < px.length; k++, o += n) b.copy(px, o, p, p + n); p += n; }
      else { const len = n * (c + 1); b.copy(px, o, p, p + len); o += len; p += len; }
    }
  }
  for (let i = 0; i + 2 < px.length; i += n) [px[i], px[i + 2]] = [px[i + 2], px[i]]; // BGR -> RGB
  if (!t.top) {
    const f = Buffer.alloc(px.length);
    for (let y = 0; y < h; y++) px.copy(f, y * w * n, (h - 1 - y) * w * n, (h - y) * w * n);
    px = f;
  }
  return { w, h, n, px };
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  if (process.argv[2] === '--png') {
    const { w, h, n, px } = decode(readFileSync(process.argv[3])); writePng(process.argv[4], w, h, px, n);
  } else {
    console.log('path\tw\th\tbpp\ttype\torigin\talpha_bits\tfooter');
    for (const r of process.argv.slice(2)) for (const p of walkFiles(r)) {
      if (!/\.tga$/i.test(p)) continue;
      const t = hdr(readFileSync(p));
      console.log([p, t.w, t.h, t.bpp, t.type, t.top ? 'top' : 'bottom', t.alpha, t.footer ? 'True' : 'False'].join('\t'));
    }
  }
}
