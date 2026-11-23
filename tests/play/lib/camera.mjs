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
