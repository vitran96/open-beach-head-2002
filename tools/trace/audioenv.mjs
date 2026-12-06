// Loudness envelope of 16-bit PCM WAVs: `node tools/trace/audioenv.mjs a.wav [b.wav]` (RMS dB per 100 ms window; two files: side by side + dB difference).
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';

export function readWav(file) {
  const b = fs.readFileSync(file);
  if (b.toString('latin1', 0, 4) !== 'RIFF' || b.toString('latin1', 8, 12) !== 'WAVE') throw new Error(`${file}: not a WAV`);
  let o = 12, fmt = null, data = null;
  while (o + 8 <= b.length) {
    const id = b.toString('latin1', o, o + 4); const n = b.readUInt32LE(o + 4), s = o + 8;
    if (id === 'fmt ') fmt = { ch: b.readUInt16LE(s + 2), rate: b.readUInt32LE(s + 4), bits: b.readUInt16LE(s + 14), tag: b.readUInt16LE(s) };
    if (id === 'data') { data = b.subarray(s, Math.min(s + n, b.length)); break; }
    o = s + n + (n & 1);
  }
  if (!fmt || !data) throw new Error(`${file}: no fmt/data chunk`);
  if (fmt.tag !== 1 || fmt.bits !== 16) throw new Error(`${file}: only 16-bit PCM`);
  return { ...fmt, data };
}
const db = (ms) => (ms > 0 ? 10 * Math.log10(ms) : -Infinity);   // ms = mean square relative to full scale 1.0

export function envelope(w, windowMs = 100) {
  const per = Math.max(1, Math.round(w.rate * windowMs / 1000)), frames = Math.floor(w.data.length / (2 * w.ch));
  const win = []; let all = 0, peak = 0;
  for (let f0 = 0; f0 < frames; f0 += per) {
    let sum = 0, n = 0;
    for (let f = f0; f < Math.min(frames, f0 + per); f++) for (let c = 0; c < w.ch; c++) {
      const v = w.data.readInt16LE((f * w.ch + c) * 2) / 32768; sum += v * v; n++; if (Math.abs(v) > peak) peak = Math.abs(v);
    }
    all += sum; win.push(db(sum / n));
  }
  return { win, rms: db(all / Math.max(1, frames * w.ch)), peak: 20 * Math.log10(peak || 0) };
}
const f1 = (x) => (Number.isFinite(x) ? x.toFixed(1) : '-inf').padStart(7);

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const files = process.argv.slice(2);
  if (files.length < 1 || files.length > 2) { console.error('usage: audioenv.mjs a.wav [b.wav]'); process.exit(2); }
  const e = files.map((f) => envelope(readWav(f)));
  const n = Math.max(...e.map((x) => x.win.length));
  console.log(files.length === 1 ? 'ms     rms_dB' : 'ms     a_dB    b_dB   b-a_dB');
  for (let i = 0; i < n; i++) {
    const row = e.map((x) => x.win[i] ?? -Infinity);
    console.log(`${String(i * 100).padStart(6)} ${row.map(f1).join(' ')}${files.length === 2 ? f1(row[1] - row[0]) : ''}`);
  }
  e.forEach((x, i) => console.log(`${files[i]}: overall RMS ${x.rms.toFixed(1)} dBFS, peak ${x.peak.toFixed(1)} dBFS`));
  if (e.length === 2) console.log(`overall RMS diff (b-a): ${(e[1].rms - e[0].rms).toFixed(1)} dB`);
}
