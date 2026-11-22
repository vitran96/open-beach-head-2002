#!/usr/bin/env node
// Parse BH2Game/ShapeData (text collision/hit shapes, spec/re/fmt-shapedata.md).
// Usage: node scripts/re/shapedata_dump.mjs ShapeData [-o OUTDIR]   (default OUTDIR out/re/P1-09)
// Prints a per-object summary, writes OUTDIR/shape<N>.obj. Exit 1 on unexplained tokens.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { fmtG, pyFloat } from './util.mjs';

function parse(text) {
  const tk = text.replace(/\/\*[\s\S]*?\*\//g, ' ').split(/[\s\x1c-\x1f\x85]+/).filter(Boolean);
  const objs = [], unknown = [];
  let i = 0, scale = 1, tr = [0, 0, 0];
  while (i < tk.length) {
    const w = tk[i++];
    if (w === 'End') break;
    if (w === 'Object') { objs.push({ parts: [] }); scale = 1; tr = [0, 0, 0]; }
    else if (w === 'Part') objs.at(-1).parts.push({ name: tk[i++], polys: [] });
    else if (w === 'ObjectEnd') continue;
    else if (w === 'Scale') scale = Number(tk[i++]);
    else if (w === 'Translate') { tr = tk.slice(i, i + 3).map(Number); i += 3; }
    else if (w === 'P') {
      const n = Number(tk[i++]);
      objs.at(-1).parts.at(-1).polys.push(Array.from({ length: n }, (_, j) => [0, 1, 2].map((c) => Number(tk[i + 3 * j + c]) * scale + tr[c])));
      i += 3 * n;
    } else unknown.push(w);
  }
  return [objs, unknown, tk.length];
}

const args = process.argv.slice(2), oi = args.indexOf('-o');
const outDir = oi >= 0 ? args[oi + 1] : 'out/re/P1-09', file = args.find((_, i) => oi < 0 || (i !== oi && i !== oi + 1));
mkdirSync(outDir, { recursive: true });
const [objs, unknown, ntok] = parse(readFileSync(file).toString('latin1'));
objs.forEach((o, k) => {
  const P = o.parts.flatMap((p) => p.polys.flat());
  const bbox = [0, 1, 2].map((c) => `(${pyFloat(Math.min(...P.map((v) => v[c])))}, ${pyFloat(Math.max(...P.map((v) => v[c])))})`);
  console.log(`shape ${k}: parts=[${o.parts.map((p) => `'${p.name}'`).join(', ')}] polys=${o.parts.reduce((s, p) => s + p.polys.length, 0)} verts=${P.length} bbox=[${bbox.join(', ')}]`);
  let f = '', b = 1;
  for (const p of o.parts) {
    f += `g ${p.name}\n`;
    for (const poly of p.polys) {
      for (const v of poly) f += `v ${v.map(fmtG).join(' ')}\n`;
      f += `f ${poly.map((_, j) => b + j).join(' ')}\n`; b += poly.length;
    }
  }
  writeFileSync(`${outDir}/shape${k}.obj`, f);
});
console.log(`tokens=${ntok} unexplained=${unknown.length}`);
process.exit(unknown.length ? 1 : 0);
