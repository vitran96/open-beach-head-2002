#!/usr/bin/env node
// Set up the ORIGINAL game to run under Wine: copy the installed layout (launcher, menu, BH2Game, Fichas, vehicles) from your ISO or installed game folder into out/wine/game
// and create a Wine prefix at out/wine/prefix. Everything stays in out/ (gitignored). Usage: node scripts/wine-setup.mjs [ISO_OR_DIR]
import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, statSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { wine, sevenZip } from './lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const src = process.argv[2] || `${root}/out/BEACHHEAD2002.iso`;
const game = `${root}/out/wine/game`;
const skip = /^(setup_.*\.exe|directx|disk1|_.*|.*\.(cab|hdr))$/i; // installers: not needed to play
mkdirSync(game, { recursive: true });

const st = statSync(src, { throwIfNoEntry: false });
if (st?.isFile()) { // ISO: extract the installed layout (launcher, menu, BH2Game, Fichas, vehicles)
  const r = spawnSync(sevenZip(), ['x', '-y', `-o${game}`, src, '-xr!setup_*.EXE', '-xr!DirectX', '-xr!Disk1', '-xr!*.cab', '-xr!*.hdr', '-xr!_*'], { stdio: ['ignore', 'ignore', 'inherit'] });
  if (r.status !== 0) { console.error('7-zip failed'); process.exit(1); }
} else if (st?.isDirectory()) { // installed game folder (the one holding BH2002.exe)
  cpSync(src, game, { recursive: true, filter: (f) => !skip.test(path.basename(f)) || f === src });
} else { console.error(`not found: ${src}`); process.exit(1); }
for (const f of ['BH2002.exe', 'bh2.ews', 'BH2Game/BH2.exe'])
  if (!existsSync(`${game}/${f}`)) { console.error(`${f} missing: need the full install layout (BH2002.exe + BH2Game/ + Fichas/)`); process.exit(1); }

if (wine(['wineboot', '-u'], game, root) !== 0) { console.error('wineboot failed'); process.exit(1); }
// The launcher opens the menu (bh2.ews, a PE with an odd extension) through the shell; make Wine run .ews files directly.
for (const a of [['.ews', '/ve', 'ewsfile'], ['ewsfile\\shell\\open\\command', '/ve', '"%1"']])
  wine(['reg', 'add', `HKCR\\${a[0]}`, a[1], '/d', a[2], '/f'], game, root);
console.log('ready: node scripts/wine-play.mjs');
