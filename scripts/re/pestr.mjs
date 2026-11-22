// usage: node scripts/re/pestr.mjs <pe> <loVA> <hiVA>  -> prints NUL-terminated strings in a VA range (tiny helper for RE notes)
import fs from 'node:fs';
const [,, f, lo, hi] = process.argv;
const b = fs.readFileSync(f);
const pe = b.readUInt32LE(0x3c), n = b.readUInt16LE(pe + 6), opt = b.readUInt16LE(pe + 20), base = b.readUInt32LE(pe + 52);
const secs = [];
for (let i = 0; i < n; i++) { const o = pe + 24 + opt + i * 40; secs.push({ va: b.readUInt32LE(o + 12), vs: b.readUInt32LE(o + 8), raw: b.readUInt32LE(o + 20) }); }
const off = (va) => { const r = va - base; for (const s of secs) if (r >= s.va && r < s.va + s.vs) return s.raw + r - s.va; return -1; };
for (let va = parseInt(lo, 16); va < parseInt(hi, 16);) {
  const o = off(va); if (o < 0) break;
  let e = o; while (b[e] && e - o < 200) e++;
  if (e > o) console.log(va.toString(16), JSON.stringify(b.slice(o, e).toString('latin1')));
  va += e - o + 1;
}
