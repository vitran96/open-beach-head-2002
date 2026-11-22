#!/usr/bin/env node
// Capture reference frames of the ORIGINAL BH2.exe under nix Wine (ADR-0008 c).
// usage: node tools/wine-ref/capture.mjs LEVEL SEC [SEC...]  -> out/ref/L<level>_<sec>s.png
// needs: out/wine/game (copy of out/assets, never modify out/assets), out/wine/run.sh
//        (see tools/wine-ref/run.sh.txt), ImageMagick `magick`, an X display (Xwayland ok).
import { spawn, execFileSync } from 'node:child_process';
import { mkdirSync } from 'node:fs';
const [level, ...secs] = process.argv.slice(2);
if (!level || !secs.length) { console.error('usage: capture.mjs LEVEL SEC...'); process.exit(2); }
mkdirSync('out/ref', { recursive: true });
// -x: match the process name only (pkill -f would kill this shell too)
const kill = () => { try { execFileSync('pkill', ['-x', 'BH2.exe']); } catch {} };
kill();
const p = spawn('out/wine/run.sh', [level], { stdio: 'ignore', detached: true });
const sleep = (s) => new Promise((r) => setTimeout(r, s * 1000));
await sleep(12); // wine start + level load; times are wall clock since launch (+-2 s)
let t0 = 12;
for (const s of secs.map(Number)) {
  if (s > t0) await sleep(s - t0);
  t0 = Math.max(t0, s);
  // root capture is 1x1 under Xwayland; capture the game window (it is the active one) by id
  const id = /0x[0-9a-f]+/.exec(execFileSync('xprop', ['-root', '_NET_ACTIVE_WINDOW']).toString())[0];
  execFileSync('magick', [`x:${id}`, `out/ref/L${level}_${s}s.png`]);
  console.log(`out/ref/L${level}_${s}s.png`);
}
kill(); p.unref();
