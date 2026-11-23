// Projection helpers for play cases (SPEC-ENGINE-004): eye (0,820,0), focal = screen width, forward = (-sin yaw cos p, sin p, -cos yaw cos p).
import { decodePng, pngDiff } from '../../../scripts/png.mjs';
import fs from 'node:fs';
const rad = Math.PI / 180;
export function project(player, pos, W = 800, H = 600) {
  const y = player.yaw * rad, p = player.pitch * rad;
  const f = [-Math.sin(y) * Math.cos(p), Math.sin(p), -Math.cos(y) * Math.cos(p)];
  const r = [Math.cos(y), 0, -Math.sin(y)], u = [Math.sin(y) * Math.sin(p), Math.cos(p), Math.cos(y) * Math.sin(p)];
  const d = [pos[0], pos[1] - 820, pos[2]], dot = (a) => a[0] * d[0] + a[1] * d[1] + a[2] * d[2];
  const z = dot(f);
  return { x: W / 2 + dot(r) * W / z, y: H / 2 - dot(u) * W / z, z };
}
// share of differing pixels in a (2h)x(2h) box around (x, y) between two PNG files
export function boxDiff(fa, fb, x, y, h = 20) {
  const a = decodePng(fs.readFileSync(fa)), b = decodePng(fs.readFileSync(fb));
  const crop = (im) => { const w = 2 * h, d = Buffer.alloc(w * w * im.bpp);
    for (let j = 0; j < w; j++) for (let i = 0; i < w; i++) im.data.copy(d, (j * w + i) * im.bpp, ((Math.round(y) - h + j) * im.w + Math.round(x) - h + i) * im.bpp, ((Math.round(y) - h + j) * im.w + Math.round(x) - h + i + 1) * im.bpp);
    return { w, h: w, bpp: im.bpp, data: d }; };
  return pngDiff(crop(a), crop(b));
}
// Free-fly camera 1500 to the side of a unit's travel axis (looking at a point `back` behind its centre), for review screenshots (dev build).
export async function sideCam(t, e, { back = 120, dist = 1500 } = {}) {
  const y = e.yaw * rad, fx = -Math.sin(y), fz = -Math.cos(y);                // heading
  const cx = e.pos[0] - fx * back, cz = e.pos[2] - fz * back, px = Math.cos(y), pz = -Math.sin(y);
  const x = cx + px * dist, z = cz + pz * dist, yaw = Math.atan2(px, pz) / rad;   // looking back along -perp
  return t.call('cheat', { action: 'free_fly', on: true, x, z, value: yaw });
}
