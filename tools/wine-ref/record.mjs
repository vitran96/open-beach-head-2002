#!/usr/bin/env node
// Record the focused niri window as PNG frames (+ mp4 if ffmpeg exists). Output stays in out/ref/rec-<time>/ (gitignored).
// usage: node tools/wine-ref/record.mjs [seconds=120]   (stop early: touch out/ref/STOP)
import { execFileSync, spawnSync } from 'node:child_process';
import { appendFileSync, existsSync, mkdirSync, rmSync } from 'node:fs';
const secs = Number(process.argv[2] ?? 120);
const dir = `out/ref/rec-${new Date().toISOString().replace(/[:.]/g, '-')}`;
mkdirSync(dir, { recursive: true }); rmSync('out/ref/STOP', { force: true });
const niri = (...a) => execFileSync('niri', ['msg', ...a], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] });
const t0 = Date.now(); let n = 0;
while (Date.now() - t0 < secs * 1000 && !existsSync('out/ref/STOP')) {
  await new Promise((r) => setTimeout(r, 70)); // ~10 fps: keeps the PNG frames small enough for minutes of recording
  let w; try { w = JSON.parse(niri('--json', 'focused-window')); } catch { continue; }
  if (!w) continue;
  try { niri('action', 'screenshot-window', '--id', String(w.id), '--path', `${dir}/f${String(n).padStart(5, '0')}.png`); } catch { continue; }
  appendFileSync(`${dir}/frames.log`, `${n}\t${Date.now() - t0}\t${w.app_id}\t${w.title}\n`); n++;
}
const fps = Math.max(1, Math.round(n / ((Date.now() - t0) / 1000)));
console.log(`${n} frames, ~${fps} fps in ${dir}`);
if (n) spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-framerate', String(fps), '-i', `${dir}/f%05d.png`, '-vf', 'pad=ceil(iw/2)*2:ceil(ih/2)*2', '-pix_fmt', 'yuv420p', `${dir}/rec.mp4`], { stdio: 'inherit' });
