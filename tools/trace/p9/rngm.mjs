// Check first RNG mismatch tick between ticks.bin and ours.json across lvl-*-s* traces.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import fs from 'node:fs';
const D = 'out/trace';
for (const d of fs.readdirSync(D).filter(x => /^lvl-\d+-s\d$/.test(x))) {
  const tf = `${D}/${d}/ticks.bin`; if (!fs.existsSync(tf) || !fs.existsSync(`${D}/${d}/ours.json`)) { console.log(d, 'missing'); continue; }
  const fd = fs.openSync(tf, 'r'); const h = Buffer.alloc(28); fs.readSync(fd, h, 0, 28, 0); const ver = h.readUInt32LE(4);
  const rs = 8 + 650*132 + 650*124 + (ver >= 2 ? 4*129 : 0), n = (fs.fstatSync(fd).size - 28)/rs; const j = JSON.parse(fs.readFileSync(`${D}/${d}/ours.json`)); const b = Buffer.alloc(8); let first = -1; const m = Math.min(n, j.rng.length);
  for (let i = 0; i < m; i++) { fs.readSync(fd, b, 0, 8, 28 + i*rs); if (b.readUInt32LE(4) !== (j.rng[i] >>> 0)) { first = i; break; } }
  console.log(`${d} orig ${n} ours ${j.rng.length} rng-first-mismatch ${first}`); fs.closeSync(fd); }
