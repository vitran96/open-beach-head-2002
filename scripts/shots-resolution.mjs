#!/usr/bin/env node
// Resolution screenshot sweep (SPEC-ENGINE-071c, R-07): 9 sizes x widescreen 0/1 x {main, options, level 1, level 9}
// -> out/shots/res/<shot>-<W>x<H>-ws<0|1>.png, each PNG's IHDR size must equal the request. Usage: node scripts/shots-resolution.mjs [--quick]
// (--quick: only 800x600 and 1920x1080). Runs the game via scripts/run.mjs with BH_CONFIG_DIR/BH_SAVE_DIR under out/ so the user's obh.ini is untouched.
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const out = `${root}/out/shots/res`;
mkdirSync(out, { recursive: true });
const all = ['640x480', '800x600', '1024x768', '1280x720', '1366x768', '1600x900', '1920x1080', '2560x1440', '3840x2160'];
const sizes = process.argv.includes('--quick') ? ['800x600', '1920x1080'] : all;
const shots = [['main', ['--ui-screen', 'main']], ['options', ['--ui-screen', 'options']], ['l1', ['--level', '1']], ['l9', ['--level', '9']]];
const env = { ...process.env, BH_CONFIG_DIR: `${root}/out/cfg-shots`, BH_SAVE_DIR: `${root}/out/save-shots` };
const ihdr = (f) => { const b = readFileSync(f); return b.toString('latin1', 1, 4) === 'PNG' ? [b.readUInt32BE(16), b.readUInt32BE(20)] : [0, 0]; };

let bad = 0, n = 0;
console.log('shot       size       ws  result');
for (const size of sizes) for (const ws of [1, 0]) for (const [name, extra] of shots) {
  const file = `${out}/${name}-${size}-ws${ws}.png`;
  const r = spawnSync(process.execPath, [`${root}/scripts/run.mjs`, '--size', size, '--widescreen', String(ws), ...extra, '--screenshot', file], { cwd: root, env, encoding: 'utf8' });
  let res = 'ok';
  try {
    const [w, h] = ihdr(file), [ew, eh] = size.split('x').map(Number);
    if (r.status !== 0) res = `exit ${r.status}`; else if (w !== ew || h !== eh) res = `size ${w}x${h}`;
  } catch { res = 'missing'; }
  if (res !== 'ok') bad++; n++;
  console.log(`${name.padEnd(10)} ${size.padEnd(10)} ${ws}   ${res}`);
}
console.log(`${n - bad}/${n} ok`);
process.exit(bad ? 1 : 0);
