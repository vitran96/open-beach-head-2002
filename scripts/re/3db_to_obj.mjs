#!/usr/bin/env node
// Parse .3DB vehicle models (spec/re/fmt-3db.md) and write OBJ + wireframe PNG previews.
// Usage: node scripts/re/3db_to_obj.mjs [-o OUTDIR] FILE.3DB...   (default OUTDIR out/re/P1-07)
// Exit 1 if any file leaves unconsumed bytes.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { writePng } from './pnglib.mjs';
import { fmtG } from './util.mjs';

class R {
  constructor(d) { this.d = d; this.p = 0; }
  u32() { const v = this.d.readUInt32LE(this.p); this.p += 4; return v; }
  f32(n) { // n omitted -> scalar, else array
    const a = Array.from({ length: n ?? 1 }, (_, i) => this.d.readFloatLE(this.p + 4 * i)); this.p += 4 * a.length;
    return n === undefined ? a[0] : a;
  }
  cstr() { const e = this.d.indexOf(0, this.p); const v = this.d.toString('latin1', this.p, e); this.p = e + 1; return v; }
  peekOne() { return this.d.readUInt32LE(this.p) === 0x3f800000; } // next 4 bytes are float 1.0 (layer marker)
}

function parse(d) {
  const r = new R(d);
  if (d.toString('latin1', 0, 4) !== '3DBF') throw new Error('bad magic');
  r.p = 4;
  const mats = [];
  for (let n = r.u32(); n > 0; n--) {
    const m = { name: r.cstr(), floats: r.f32(18), flags: r.u32(), alpha: r.f32(), tex: [r.cstr()] };
    while (r.peekOne()) { r.p += 4; m.tex.push(r.cstr()); } // extra texture layers: float 1.0 + name
    mats.push(m);
  }
  const node = (root = false) => {
    const n = { name: r.cstr() };
    if (root) n.pad = r.u32();
    else { n.nv = r.u32(); n.nr = r.u32(); n.nf = r.u32(); n.bbox = r.f32(6); }
    n.xform = r.f32(24);
    if (!root) {
      n.pos = Array.from({ length: n.nv }, () => r.f32(3));
      n.rec = Array.from({ length: n.nr }, () => [r.u32(), r.f32(3), r.f32(2)]);
      n.groups = [];
      for (let tot = 0; tot < n.nf;) {
        const z = r.u32(), cnt = r.u32(), mat = r.u32();
        n.groups.push([z, mat, Array.from({ length: 3 * cnt }, () => r.u32())]); tot += cnt;
        if (tot > n.nf) throw new Error('face count overrun');
      }
    }
    n.kids = Array.from({ length: r.u32() }, () => node());
    return n;
  };
  const root = node(true);
  return [mats, root, r.p];
}

function* walk(n) { yield n; for (const k of n.kids) yield* walk(k); }

function writeObj(file, mats, root) {
  let o = '', base = 1, nb = 1;
  for (const n of walk(root)) {
    if (!n.pos) continue;
    o += `o ${n.name}\n`;
    for (const [x, y, z] of n.pos) o += `v ${fmtG(x)} ${fmtG(y)} ${fmtG(z)}\n`;
    for (const [, nm] of n.rec) o += `vn ${nm.map(fmtG).join(' ')}\n`;
    for (const [, , uv] of n.rec) o += `vt ${uv.map(fmtG).join(' ')}\n`;
    for (const [, mat, tris] of n.groups) {
      o += mat < mats.length ? `usemtl ${mats[mat].name}\n` : '';
      for (let i = 0; i < tris.length; i += 3)
        o += 'f ' + tris.slice(i, i + 3).map((t) => `${base + n.rec[t][0]}/${nb + t}/${nb + t}`).join(' ') + '\n';
    }
    base += n.pos.length; nb += n.rec.length;
  }
  writeFileSync(file, o);
}

/** Wireframe preview, side (z,y) and top (x,z) views, children offset by their pivot. */
function writePreview(file, root, W = 480, H = 360) {
  const img = Buffer.alloc(W * H * 3, 0xff), segs = [], pts = [];
  const line = ([x0, y0], [x1, y1], ox, oy, sc) => {
    for (let i = 0; i < 61; i++) {
      const t = i / 60, x = Math.trunc(ox + (x0 + (x1 - x0) * t) * sc), y = Math.trunc(oy - (y0 + (y1 - y0) * t) * sc);
      if (x >= 0 && x < W && y >= 0 && y < H) img.fill(0, (y * W + x) * 3, (y * W + x) * 3 + 3);
    }
  };
  for (const n of walk(root)) {
    if (!n.pos) continue;
    const t = n.xform.slice(9, 12), pos = n.pos.map((p) => [p[0] + t[0], p[1] + t[1], p[2] + t[2]]);
    pts.push(...pos); segs.push([n, pos]);
  }
  const ext = Math.max(...pts.flat().map(Math.abs), 1), sc = (Math.min(W >> 1, H) / 2 - 4) / ext;
  for (const [n, pos] of segs) for (const [, , tris] of n.groups) for (let i = 0; i < tris.length; i += 3) {
    const v = tris.slice(i, i + 3).map((t) => pos[n.rec[t][0]]);
    for (const [a, b] of [[0, 1], [1, 2], [2, 0]]) {
      line([v[a][2], v[a][1]], [v[b][2], v[b][1]], W * 0.25, H * 0.5, sc);
      line([v[a][0], v[a][2]], [v[b][0], v[b][2]], W * 0.75, H * 0.5, sc);
    }
  }
  writePng(file, W, H, img, 3);
}

const args = process.argv.slice(2);
const oi = args.indexOf('-o'), outDir = oi >= 0 ? args[oi + 1] : 'out/re/P1-07';
const files = args.filter((_, i) => oi < 0 || (i !== oi && i !== oi + 1));
mkdirSync(outDir, { recursive: true });
let bad = 0;
for (const f of files) {
  const d = readFileSync(f), [mats, root, used] = parse(d), nodes = [...walk(root)];
  console.log(`${path.basename(f)}: size=${d.length} consumed=${used} mats=${mats.length} nodes=${nodes.length - 1} verts=${nodes.reduce((s, n) => s + (n.pos?.length ?? 0), 0)} tris=${nodes.reduce((s, n) => s + (n.nf ?? 0), 0)} ${used === d.length ? 'OK' : 'LEFTOVER'}`);
  bad += used !== d.length;
  const b = path.join(outDir, path.parse(f).name);
  writeObj(`${b}.obj`, mats, root); writePreview(`${b}.png`, root);
}
process.exit(bad ? 1 : 0);
