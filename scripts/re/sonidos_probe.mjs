#!/usr/bin/env node
// Parse Fichas/sfx/sonidos.dat (spec/re/fmt-sonidos.md); write WAVs to out/re/P1-13/.
// Usage: node scripts/re/sonidos_probe.mjs [sonidos.dat] [outdir]
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';

function parse(d) {
  const first = d.readUInt32LE(0);
  if (first % 4 || first < 4) throw new Error('bad first offset');
  const n = first / 4, offs = [...Array.from({ length: n }, (_, i) => d.readUInt32LE(i * 4)), d.length];
  return offs.slice(0, n).map((o, i) => {
    const end = offs[i + 1];
    if (!(o < end && end <= d.length)) throw new Error(`entry ${i} bounds`);
    const [size, z1, z2, rate, bits, junk] = Array.from({ length: 6 }, (_, k) => d.readUInt32LE(o + 4 * k));
    if (z1 || z2 || size !== end - o - 24) throw new Error(`entry ${i} layout mismatch`);
    return { off: o, size, rate, bits, junk, pcm: d.subarray(o + 24, end) };
  });
}
function peakRms(e) {
  let a;
  if (e.bits === 16) { if (e.pcm.length % 2) throw new Error('odd 16-bit data'); a = Array.from({ length: e.pcm.length / 2 }, (_, i) => e.pcm.readInt16LE(2 * i)); }
  else a = Array.from(e.pcm, (b) => (b > 127 ? b - 256 : b)); // bits==0 => signed 8-bit (likely)
  return [a.reduce((m, x) => Math.max(m, Math.abs(x)), 0), Math.sqrt(a.reduce((s, x) => s + x * x, 0) / a.length), a.length];
}
function wav(rate, bits, pcm) { // 44-byte mono PCM header
  const h = Buffer.alloc(44), w = bits / 8;
  h.write('RIFF', 0); h.writeUInt32LE(36 + pcm.length, 4); h.write('WAVEfmt ', 8); h.writeUInt32LE(16, 16);
  h.writeUInt16LE(1, 20); h.writeUInt16LE(1, 22); h.writeUInt32LE(rate, 24); h.writeUInt32LE(rate * w, 28);
  h.writeUInt16LE(w, 32); h.writeUInt16LE(bits, 34); h.write('data', 36); h.writeUInt32LE(pcm.length, 40);
  return Buffer.concat([h, pcm]);
}
const src = process.argv[2] || 'out/assets/Fichas/sfx/sonidos.dat', od = process.argv[3] || 'out/re/P1-13';
const d = readFileSync(src), es = parse(d);
if (4 * es.length + es.reduce((s, e) => s + 24 + e.size, 0) !== d.length) throw new Error('coverage gap');
mkdirSync(od, { recursive: true });
es.forEach((e, i) => {
  const [pk, rms, ns] = peakRms(e);
  console.log(`entry ${i} off=${e.off} bytes=${e.size} rate=${e.rate} bits=${e.bits} samples=${ns} dur=${(ns / e.rate).toFixed(2)}s peak=${pk} rms=${rms.toFixed(0)}`);
  writeFileSync(`${od}/sonido_${i}.wav`, e.bits === 16 ? wav(e.rate, 16, e.pcm) : wav(e.rate, 8, Buffer.from(e.pcm, 0, e.pcm.length).map((b) => (b + 128) & 255)));
});
console.log(`OK: ${es.length} entries cover ${d.length} bytes`);
