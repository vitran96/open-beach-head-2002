#!/usr/bin/env node
// Usage: node scripts/re/wav_info.mjs <wav-dir> <xm-dir>
//   -> TSV for WAVs (fmt tag, ch, rate, bits, secs) and XMs (name, version, channels, patterns, instruments, song length).
import { readdirSync, readFileSync } from 'node:fs';

const wav = (p) => {
  const b = readFileSync(p);
  if (b.toString('latin1', 0, 4) !== 'RIFF' || b.toString('latin1', 8, 12) !== 'WAVE') throw new Error('not RIFF/WAVE');
  let i = 12, fmt, data;
  while (i + 8 <= b.length) {
    const cid = b.toString('latin1', i, i + 4), sz = b.readUInt32LE(i + 4);
    if (cid === 'fmt ') fmt = [b.readUInt16LE(i + 8), b.readUInt16LE(i + 10), b.readUInt32LE(i + 12), b.readUInt32LE(i + 16), 0, b.readUInt16LE(i + 22)];
    if (cid === 'data') data = sz;
    i += 8 + sz + (sz & 1);
  }
  const [tag, ch, rate, brate, , bits] = fmt;
  return [tag, ch, rate, bits, data, (data / brate).toFixed(2)];
};
const xm = (p) => {
  const b = readFileSync(p);
  if (b.toString('latin1', 0, 17) !== 'Extended Module: ') throw new Error('not XM');
  const name = b.toString('latin1', 17, 37).replace(/[\0 ]+$/, '');
  return [name, b.readUInt16LE(58), b.readUInt16LE(68), b.readUInt16LE(70), b.readUInt16LE(72), b.readUInt16LE(64)];
};
const ls = (d, ext) => readdirSync(d).sort().filter((f) => f.toLowerCase().endsWith(ext));
console.log('file\ttag\tch\trate\tbits\tdata_bytes\tsecs');
for (const f of ls(process.argv[2], '.wav')) console.log([f, ...wav(`${process.argv[2]}/${f}`)].join('\t'));
for (const f of ls(process.argv[3], '.xm')) console.log([f, ...xm(`${process.argv[3]}/${f}`)].join('\t'));
