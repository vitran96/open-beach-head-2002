// Shared helpers for the RE probes (ADR-0007): PNG writer, C-style %g, Python-style float repr, sorted tree walk.
import { deflateSync, crc32 } from 'node:zlib';
import { readdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';

/** Minimal PNG writer. raw = Buffer of w*h*ch bytes; ch: 1 gray, 3 rgb, 4 rgba. */
export function writePng(file, w, h, raw, ch) {
  const ct = { 1: 0, 3: 2, 4: 6 }[ch];
  const rows = Buffer.alloc(h * (w * ch + 1));
  for (let y = 0; y < h; y++) Buffer.from(raw.buffer, raw.byteOffset + y * w * ch, w * ch).copy(rows, y * (w * ch + 1) + 1);
  const chunk = (t, d) => {
    const b = Buffer.alloc(12 + d.length);
    b.writeUInt32BE(d.length, 0); b.write(t, 4, 'latin1'); d.copy(b, 8);
    b.writeUInt32BE(crc32(b.subarray(4, 8 + d.length)), 8 + d.length);
    return b;
  };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = ct;
  writeFileSync(file, Buffer.concat([Buffer.from('\x89PNG\r\n\x1a\n', 'latin1'), chunk('IHDR', ihdr),
    chunk('IDAT', deflateSync(rows)), chunk('IEND', Buffer.alloc(0))]));
}

/** printf("%g"): 6 significant digits, trailing zeros stripped. */
export function fmtG(x) {
  if (x === 0) return Object.is(x, -0) ? '-0' : '0';
  if (!Number.isFinite(x)) return Number.isNaN(x) ? 'nan' : x < 0 ? '-inf' : 'inf';
  const e = Number(x.toExponential(5).split('e')[1]);
  if (e < -4 || e >= 6) {
    const [m, ex] = x.toExponential(5).split('e');
    return `${m.replace(/\.?0+$/, '')}e${ex[0]}${ex.slice(1).padStart(2, '0')}`;
  }
  return x.toFixed(5 - e).replace(/(\.\d*?)0+$/, '$1').replace(/\.$/, '');
}

/** Python repr() of a float. */
export const pyFloat = (x) => (Number.isInteger(x) ? x.toFixed(1) : String(x));

/** Like sorted(os.walk(root)) file listing: dirs sorted by path, files sorted within each. Returns full paths. */
export function walkFiles(root) {
  const dirs = new Map();
  const rec = (d) => {
    const ents = readdirSync(d, { withFileTypes: true });
    dirs.set(d, ents.filter((e) => !e.isDirectory()).map((e) => e.name).sort());
    for (const e of ents) if (e.isDirectory()) rec(path.join(d, e.name));
  };
  rec(root);
  return [...dirs.keys()].sort().flatMap((d) => dirs.get(d).map((f) => path.join(d, f)));
}
