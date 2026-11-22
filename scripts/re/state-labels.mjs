#!/usr/bin/env node
// Emit "address<TAB>name" for every state-switch case of the enemy AI (BH2.exe 0x4051C8): jump tables recovered by reading the exe.
// Usage: node scripts/re/state-labels.mjs <BH2.exe> > spec/re/exe-names.tsv   (names are our own; REA edits are not persisted, so this file is the record)
import fs from 'node:fs';
const b = fs.readFileSync(process.argv[2] || 'out/assets/BH2Game/BH2.exe');
const rd = (va) => b.readUInt32LE(va - 0x401000 + 0x400);
const T = { tank: [0x415130, 12], apc: [0x415170, 19], c130: [0x4151cc, 7], jet: [0x415210, 17], bomber: [0x415264, 6], cobra: [0x41527c, 16], ch53: [0x4152cc, 15] };
const out = ['0x4051c8\tenemy_ai_update', '0x4154b7\tprojectile_and_hit_update'];
for (const [u, [tab, n]] of Object.entries(T)) {
  const m = new Map();
  for (let i = 0; i < n; i++) { const t = rd(tab + 4 * i); m.set(t, [...(m.get(t) || []), i]); }
  for (const [t, s] of m) out.push(`0x${t.toString(16)}\t${u}_state_${s.map((x) => x.toString(16)).join('_')}`);
}
console.log(out.join('\n'));
