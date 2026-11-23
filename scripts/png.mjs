// PNG decode + pixel diff shared by play-test.mjs and play cases (SPEC-DEBUG-067).
import assert from 'node:assert/strict';
import zlib from 'node:zlib';
// ---- PNG: 8-bit RGB/RGBA, non-interlaced (SPEC-DEBUG-067) ----
export function decodePng(buf) {
  assert(buf.length > 33 && buf.readUInt32BE(0) === 0x89504e47, 'not a PNG');
  let w, h, bpp, idat = [];
  for (let o = 8; o < buf.length;) {
    const len = buf.readUInt32BE(o), type = buf.toString('latin1', o + 4, o + 8), d = buf.subarray(o + 8, o + 8 + len);
    if (type === 'IHDR') {
      w = d.readUInt32BE(0); h = d.readUInt32BE(4);
      assert(d[8] === 8 && (d[9] === 2 || d[9] === 6) && d[12] === 0, `unsupported PNG (depth ${d[8]}, color ${d[9]}, interlace ${d[12]})`);
      bpp = d[9] === 2 ? 3 : 4;
    } else if (type === 'IDAT') idat.push(d);
    o += 12 + len;
  }
  const raw = zlib.inflateSync(Buffer.concat(idat)), stride = w * bpp, out = Buffer.alloc(h * stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], src = y * (stride + 1) + 1, dst = y * stride;
    for (let i = 0; i < stride; i++) {
      const a = i >= bpp ? out[dst + i - bpp] : 0, b = y ? out[dst - stride + i] : 0, c = y && i >= bpp ? out[dst - stride + i - bpp] : 0;
      const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
      const pred = [0, a, b, (a + b) >> 1, pa <= pb && pa <= pc ? a : pb <= pc ? b : c][f];
      assert(f <= 4, `bad PNG filter ${f}`);
      out[dst + i] = (raw[src + i] + pred) & 255;
    }
  }
  return { w, h, bpp, data: out };
}

// share of pixels with any RGB channel differing by more than 24; 1 when the sizes differ
export function pngDiff(a, b) {
  if (a.w !== b.w || a.h !== b.h) return 1;
  let bad = 0;
  for (let p = 0; p < a.w * a.h; p++)
    for (let c = 0; c < 3; c++) if (Math.abs(a.data[p * a.bpp + c] - b.data[p * b.bpp + c]) > 24) { bad++; break; }
  return bad / (a.w * a.h);
}

