#!/usr/bin/env node
// One screenshot under the niri Wayland session, always written under out/ (gitignored).
//   node tools/wine-ref/shot.mjs screen [OUT.png]               whole output (grim, wlr-screencopy) - captures EVERYTHING on screen
//   node tools/wine-ref/shot.mjs region X,Y,WxH [OUT.png]       a screen rectangle (grim)
//   node tools/wine-ref/shot.mjs window APP_ID [OUT.png]        one window by app id (niri's own screenshot-window; no install needed)
// Default OUT: out/ref/shot-<time>.png. For a game window in a private display (no desktop in the picture) use video.mjs instead.
import { execFileSync, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync } from 'node:fs';
import path from 'node:path';

const [what, arg, out0] = process.argv.slice(2);
const usage = () => { console.error('usage: shot.mjs screen [OUT] | region X,Y,WxH [OUT] | window APP_ID [OUT]'); process.exit(2); };
if (!['screen', 'region', 'window'].includes(what)) usage();
const outArg = what === 'screen' ? arg : out0;
const out = path.resolve(outArg ?? `out/ref/shot-${new Date().toISOString().replace(/[:.]/g, '-')}.png`);
if (!out.startsWith(`${process.cwd()}/out/`)) { console.error('OUT must be under out/'); process.exit(2); }
mkdirSync(path.dirname(out), { recursive: true });

if (what === 'window') {
  if (!arg) usage();
  const w = JSON.parse(execFileSync('niri', ['msg', '--json', 'windows'], { encoding: 'utf8' })).find((x) => x.app_id === arg);
  if (!w) { console.error(`no window with app id ${arg}`); process.exit(1); }
  execFileSync('niri', ['msg', 'action', 'screenshot-window', '--id', String(w.id), '--path', out]);
  for (let i = 0; i < 60 && !existsSync(out); i++) await new Promise((r) => setTimeout(r, 25)); // niri writes asynchronously
  await new Promise((r) => setTimeout(r, 50));
} else {
  let g = [];
  if (what === 'region') { // X,Y,WxH -> grim's "X,Y WxH"
    const m = /^(\d+),(\d+),(\d+)x(\d+)$/.exec(arg ?? ''); if (!m) usage();
    g = ['-g', `${m[1]},${m[2]} ${m[3]}x${m[4]}`];
  }
  const onPath = !spawnSync('grim', ['-h'], { stdio: 'ignore' }).error;
  const r = onPath ? spawnSync('grim', [...g, out], { stdio: 'inherit' }) : spawnSync('nix', ['develop', '--offline', '-c', 'grim', ...g, out], { stdio: 'inherit' });
  if (r.status) process.exit(r.status);
}
if (!existsSync(out)) { console.error('no file written'); process.exit(1); }
console.log(out);
