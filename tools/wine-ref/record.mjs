#!/usr/bin/env node
// Record EVERY window of the original game (app ids bh2*) under niri, each into its own folder, plus an event log.
// Output stays in out/ref/rec-<time>/ (gitignored). usage: node tools/wine-ref/record.mjs [max-seconds=1800]
// Stop: touch out/ref/STOP. Identical consecutive frames of a window are dropped to save disk.
import { execFileSync, spawnSync } from 'node:child_process';
import { appendFileSync, existsSync, mkdirSync, readFileSync, rmSync, readdirSync } from 'node:fs';
import { createHash } from 'node:crypto';
const secs = Number(process.argv[2] ?? 1800);
const dir = `${process.cwd()}/out/ref/rec-${new Date().toISOString().replace(/[:.]/g, '-')}`;
mkdirSync(dir, { recursive: true }); rmSync(`${process.cwd()}/out/ref/STOP`, { force: true });
const niri = (...a) => execFileSync('niri', ['msg', ...a], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] });
const t0 = Date.now(), now = () => Date.now() - t0;
const log = (m) => appendFileSync(`${dir}/events.log`, `${now()}\t${m}\n`);
const last = new Map(), seen = new Map(), count = new Map();
while (now() < secs * 1000 && !existsSync(`${process.cwd()}/out/ref/STOP`)) {
  await new Promise((r) => setTimeout(r, 60));
  let ws; try { ws = JSON.parse(niri('--json', 'windows')).filter((w) => /bh2/i.test(w.app_id ?? '')); } catch { continue; }
  const ids = new Set(ws.map((w) => w.id));
  for (const id of [...seen.keys()]) if (!ids.has(id)) { log(`closed\t${id}\t${seen.get(id)}`); seen.delete(id); }
  for (const w of ws) {
    const key = `${w.app_id}\t${w.title}\t${w.layout?.window_size}`;
    if (seen.get(w.id) !== key) { log(`${seen.has(w.id) ? 'changed' : 'opened'}\t${w.id}\t${key}`); seen.set(w.id, key); }
    const sub = `${dir}/${w.app_id}-${w.id}`; mkdirSync(sub, { recursive: true });
    const n = count.get(w.id) ?? 0, f = `${sub}/f${String(n).padStart(5, '0')}.png`;
    try { niri('action', 'screenshot-window', '--id', String(w.id), '--path', f); } catch { continue; }
    for (let i = 0; i < 40 && !existsSync(f); i++) await new Promise((r) => setTimeout(r, 25)); // niri writes the file asynchronously
    if (!existsSync(f)) continue;
    await new Promise((r) => setTimeout(r, 30));
    const h = createHash('sha1').update(readFileSync(f)).digest('hex');
    if (h === last.get(w.id)) { rmSync(f); continue; }
    last.set(w.id, h); count.set(w.id, n + 1); appendFileSync(`${sub}/frames.log`, `${n}\t${now()}\n`);
  }
}
console.log(`stopped after ${Math.round(now() / 1000)} s, output in ${dir}`);
for (const sub of readdirSync(dir, { withFileTypes: true }).filter((d) => d.isDirectory()))
  if (readdirSync(`${dir}/${sub.name}`).some((f) => f.endsWith('.png')))
    spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-framerate', '8', '-i', `${dir}/${sub.name}/f%05d.png`, '-vf', 'pad=ceil(iw/2)*2:ceil(ih/2)*2', '-pix_fmt', 'yuv420p', `${dir}/${sub.name}.mp4`], { stdio: 'inherit' });
