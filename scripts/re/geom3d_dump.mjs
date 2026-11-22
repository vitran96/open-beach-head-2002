#!/usr/bin/env node
// Parse BH2Game/Geometry.3D (text scene script, spec/re/fmt-geometry3d.md).
// Usage: node scripts/re/geom3d_dump.mjs Geometry.3D [-o OUTDIR]   (default OUTDIR out/re/P1-08)
// Writes OUTDIR/entries.tsv, texmaps.tsv and one OBJ per object that has polygons. Exit 1 if any token is unexplained.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { fmtG, pyFloat } from './util.mjs';

const VPT = { BoundingVol: 3, Smooth: 4, SmoothL: 6, Vertices: 3, Textured: 6, TexturedL: 8,
  Reflected: 6, ReflectedL: 6, TxtrAlpha: 6, SortTxtr: 6, ConvertTexturedL: 8 };
// command -> number of arguments (a file name counts as one arg)
const ARGS = { Color: 3, SetTexture: 3, SetTextureInc: 2, RenderState: 1, LightDistant: 8, LightPoint: 9,
  LightSpot: 13, LightMask: 1, Object: 1, Rotate: 3, Translate: 3, RotateInc: 3, Visible: 1,
  TxtrAdjust: 3, TextureScale: 1, Instance: 1, InstanceBackup: 1, Copy: 1, Link: 1, PolyType: 1,
  TextureMap: 5, Animated: 6, Film: 6, ColorKeyed: 5 };
const NOARG = new Set(['ObjectInc', 'ObjectEnd', 'DisableTexture', 'ZBufferOn', 'ZBufferOff', 'ZBufferWritesOn', 'ZBufferWritesOff', 'Backup', 'End']);
const WS = '[^\\s\\x1c-\\x1f\\x85]+';

function parse(text) {
  // comments are skipped like unknown words by the game; stripping them is equivalent
  const blank = (m) => ' '.repeat(m.length);
  const tk = [...text.replace(/\/\*[\s\S]*?\*\//g, blank).replace(/\/\/[^\n]*/g, blank).matchAll(new RegExp(WS, 'g'))].map((m) => [m.index, m[0]]);
  const objs = new Map(), texmaps = [], stats = new Map(), unknown = [];
  const inc = (k, by = 1) => stats.set(k, (stats.get(k) ?? 0) + by);
  const sections = [...text.matchAll(/\/\*\*\*([^\n]*?)\*\*\*\//g)].map((m) => [m.index, m[1].trim()]);
  const sec = (off) => sections.findLast(([o]) => o < off)?.[1] ?? '';
  const mk = (idx, off) => { const o = { idx, off, section: sec(off), items: [], visible: 1, link: null, inst: null, xl: ['0', '0', '0'], copies: [], lights: [] }; objs.set(idx, o); return o; };
  let i = 0, cur = null, polytype = null, idx = -1;
  const rel = (k) => (k < 0 ? idx + k : k);
  while (i < tk.length) {
    const [off, w] = tk[i++];
    if (w === 'POLY' && i === 1) { inc('header'); continue; }
    if (w === 'End') { inc('End'); break; }
    if (w === 'Polygon') {
      const n = Number(tk[i++][1]), k = VPT[polytype];
      const vs = Array.from({ length: n }, (_, j) => tk.slice(i + j * k, i + (j + 1) * k).map((x) => Number(x[1])));
      i += n * k; cur.items.push([polytype, vs]); inc('Polygon'); inc('vertex_lines', n); continue;
    }
    if (Object.hasOwn(ARGS, w)) {
      const a = tk.slice(i, i + ARGS[w]).map((x) => x[1]); i += ARGS[w]; inc(w);
      if (w === 'PolyType') { polytype = a[0]; if (!(a[0] in VPT)) throw new Error(a[0]); }
      else if (w === 'Object') { idx = Number(a[0]); cur = mk(idx, off); }
      else if (w === 'TextureScale') { // optional 2nd number exists in 2 spots; loader ignores it
        if (/^-?\d+$/.test(tk[i]?.[1]) && tk[i + 1]?.[1] === 'Polygon') { i++; inc('TextureScale2'); }
      }
      else if (w === 'Visible') cur.visible = Number(a[0]);
      else if (w === 'Translate') cur.xl = a.map((x) => pyFloat(Number(x)));
      else if (w === 'Link') cur.link = rel(Number(a[0]));
      else if (w === 'Instance') { cur.inst = rel(Number(a[0])); cur.items = objs.get(cur.inst).items; }
      else if (w === 'Copy') { const k = rel(Number(a[0])); cur.copies.push(k); cur.items = cur.items.concat(objs.get(k).items); }
      else if (w.startsWith('Light')) cur.lights.push([w, a]);
      else if (['TextureMap', 'Animated', 'Film', 'ColorKeyed'].includes(w)) texmaps.push([w, a]);
      continue;
    }
    if (NOARG.has(w)) {
      inc(w);
      if (w === 'ObjectInc') { idx++; cur = mk(idx, off); }
      if (w === 'ObjectEnd') cur.end = off;
      continue;
    }
    unknown.push([off, w]);
  }
  return [objs, texmaps, stats, unknown, tk.length];
}

const args = process.argv.slice(2), oi = args.indexOf('-o');
const outDir = oi >= 0 ? args[oi + 1] : 'out/re/P1-08', file = args.find((_, i) => oi < 0 || (i !== oi && i !== oi + 1));
mkdirSync(outDir, { recursive: true });
const [objs, texmaps, stats, unknown, ntok] = parse(readFileSync(file).toString('latin1'));
let tsv = 'idx\tsection\toffset\tend\tvisible\tlink\tinstance_of\tcopies\tpolys\tverts\tlights\ttranslate\n';
for (const [k, o] of [...objs].sort((a, b) => a[0] - b[0])) {
  const nv = o.items.reduce((s, [, v]) => s + v.length, 0);
  tsv += [k, o.section, o.off, o.end ?? -1, o.visible, o.link ?? 'None', o.inst ?? 'None', `[${o.copies.join(', ')}]`,
    o.items.length, nv, o.lights.length, `(${o.xl.join(', ')})`].join('\t') + '\n';
  if (o.items.length && o.inst === null) {
    let f = '', b = 1;
    for (const [, vs] of o.items) {
      for (const v of vs) f += `v ${v.slice(0, 3).map(fmtG).join(' ')}\n`;
      f += `f ${vs.map((_, j) => b + j).join(' ')}\n`; b += vs.length;
    }
    writeFileSync(`${outDir}/obj${String(k).padStart(3, '0')}_${o.section.replace(/\W+/g, '_')}.obj`, f);
  }
}
writeFileSync(`${outDir}/entries.tsv`, tsv);
writeFileSync(`${outDir}/texmaps.tsv`, texmaps.map(([w, a]) => `${w}\t${a.join('\t')}\n`).join(''));
console.log(`tokens=${ntok} objects=${objs.size} texture-decls=${texmaps.length} unexplained=${unknown.length}`);
console.log(`{${[...stats].map(([k, v]) => `'${k}': ${v}`).join(', ')}}`);
for (const u of unknown.slice(0, 10)) console.log('UNEXPLAINED', `(${u[0]}, '${u[1]}')`);
process.exit(unknown.length ? 1 : 0);
