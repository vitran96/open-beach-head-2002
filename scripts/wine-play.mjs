#!/usr/bin/env node
// Play the ORIGINAL game under Wine from the launcher/menu to the game (after scripts/wine-setup.mjs). Usage: node scripts/wine-play.mjs [LEVEL]
// With LEVEL the game starts straight in that level (BeachheadIn line 1 is rewritten); without it BeachheadIn is removed so the full launcher/menu shows.
import { existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { wine } from './lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const game = `${root}/out/wine/game`;
if (!existsSync(`${game}/BH2002.exe`)) { console.error('run: node scripts/wine-setup.mjs [ISO_OR_DIR] first'); process.exit(1); }
const level = process.argv[2];
if (level === undefined) rmSync(`${game}/BeachheadIn`, { force: true }); // a leftover from video.mjs/a previous run would skip the menu
else {
  if (!/^[1-9]\d*$/.test(level)) { console.error('usage: node scripts/wine-play.mjs [LEVEL]'); process.exit(2); }
  const f = `${game}/BeachheadIn`, rest = existsSync(f) ? readFileSync(f, 'latin1').split('\r\n').slice(1) : ['1024', '1', '0', '1', '16', ''];
  writeFileSync(f, [level, ...rest].join('\r\n'), 'latin1'); // lines: level, width, MouseInvert, MouseMode, Fx, 16
}
process.exit(wine(['BH2002.exe'], game, root));
