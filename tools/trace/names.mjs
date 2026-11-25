// Map an original-exe address to the enclosing named function from spec/re/exe-names.tsv (VL-04).
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

const TSV = fileURLToPath(new URL('../../spec/re/exe-names.tsv', import.meta.url));

export function parseNames(text) {
  return text.split('\n').map((l) => l.split('\t')).filter((c) => /^0x[0-9a-f]+$/i.test(c[0] ?? '') && c[1])
    .map((c) => ({ addr: parseInt(c[0], 16), name: c[1] })).sort((a, b) => a.addr - b.addr);
}

// Greatest named start <= addr, as "name+0xOFF"; null below the first entry. shortcut: no function-size check, so a gap after the last name over-attributes.
export function nameOf(addr, names = parseNames(readFileSync(TSV, 'utf8'))) {
  let hit = null;
  for (const n of names) { if (n.addr <= addr) hit = n; else break; }
  return hit ? `${hit.name}+0x${(addr - hit.addr).toString(16)}` : null;
}
