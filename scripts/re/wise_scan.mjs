#!/usr/bin/env node
// Probe a Wise installer overlay: walk back-to-back raw-deflate streams (each followed by a 4-byte CRC).
// Usage: node scripts/re/wise_scan.mjs <setup.exe> <start_offset> <outdir>  -> writes outdir/NNNN.bin + prints index.
// shortcut: assumes streams are contiguous with a 4-byte trailer; stops at the first offset that is not a deflate stream.
import { readFileSync, writeFileSync } from 'node:fs';
import { crc32, inflateRawSync } from 'node:zlib';

const d = readFileSync(process.argv[2]), out = process.argv[4];
let off = Number(process.argv[3]), n = 0;
while (off < d.length) {
  let r, used;
  try {
    const res = inflateRawSync(d.subarray(off), { info: true });
    r = res.buffer; used = res.engine.bytesWritten;
  } catch (e) { console.log('stop at', off, e.message); break; }
  writeFileSync(`${out}/${String(n).padStart(4, '0')}.bin`, r);
  const ok = crc32(r) === d.readUInt32LE(off + used);
  console.log(n, off, used, r.length, r.subarray(0, 8).toString('hex'), ok ? 'True' : 'False');
  off += used + 4; n++;
}
