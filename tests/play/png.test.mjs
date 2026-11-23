// PNG decoder and diff (scripts/png.mjs) on a tiny hand-built image: filters 0, 1 and 2.
import { it } from 'node:test';
import zlib from 'node:zlib';
import assert from 'node:assert/strict';
import { decodePng, pngDiff } from '../../scripts/png.mjs';

it('png decode and diff', () => {
  const crc = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xedb88320 & -(c & 1)); } return ~c >>> 0; };
  const chunk = (t, d) => { const h = Buffer.alloc(8); h.writeUInt32BE(d.length); h.write(t, 4, 'latin1'); const c = Buffer.alloc(4); c.writeUInt32BE(crc(Buffer.concat([h.subarray(4), d]))); return Buffer.concat([h, d, c]); };
  const px = [[10, 20, 30, 255, 40, 50, 60, 255], [70, 80, 90, 255, 100, 110, 120, 255], [130, 140, 150, 255, 160, 170, 180, 255]];   // 2x3 RGBA
  const rows = px.map((r, y) => {                                   // filters 0 (none), 1 (sub), 2 (up) exercise the decoder; real shots cover 3 and 4
    const f = [0, 1, 2][y], o = Buffer.from([f, ...r]);
    for (let i = 4 * 2; i >= 1; i--) o[i] = (o[i] - (f === 1 && i > 4 ? o[i - 4] : 0) - (f === 2 ? px[y - 1][i - 1] : 0)) & 255;
    return o;
  });
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(2, 0); ihdr.writeUInt32BE(3, 4); ihdr[8] = 8; ihdr[9] = 6;
  const png = Buffer.concat([Buffer.from('89504e470d0a1a0a', 'hex'), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(Buffer.concat(rows))), chunk('IEND', Buffer.alloc(0))]);
  const d = decodePng(png);
  assert.deepEqual([d.w, d.h, [...d.data]], [2, 3, px.flat()]);
  assert.equal(pngDiff(d, d), 0);
  const e = decodePng(png); e.data[0] = 200;
  assert(pngDiff(d, e) > 0.1 && pngDiff(d, { ...e, w: 3 }) === 1);
});
