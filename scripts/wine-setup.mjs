#!/usr/bin/env node
// Set up the ORIGINAL game to run under Wine: copy BH2Game from your ISO or installed game folder into out/wine/game
// and create a Wine prefix at out/wine/prefix. Everything stays in out/ (gitignored). Usage: node scripts/wine-setup.mjs [ISO_OR_DIR]
import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readdirSync, rmSync, statSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { wine } from './lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const src = process.argv[2] || `${root}/out/BEACHHEAD2002.iso`;
const game = `${root}/out/wine/game`;
const find = (dir, name) => readdirSync(dir).find((f) => f.toLowerCase() === name.toLowerCase());
mkdirSync(game, { recursive: true });

const st = statSync(src, { throwIfNoEntry: false });
if (st?.isFile()) { // ISO: only the game folder is needed
  const r = spawnSync('7z', ['x', '-y', `-o${root}/out/wine/iso`, src, 'BH2Game/*'], { stdio: ['ignore', 'ignore', 'inherit'] });
  if (r.status !== 0) { console.error('7z failed'); process.exit(1); }
  cpSync(`${root}/out/wine/iso/BH2Game`, game, { recursive: true });
  rmSync(`${root}/out/wine/iso`, { recursive: true });
} else if (st?.isDirectory()) { // installed game folder, or a folder that contains BH2Game
  const sub = find(src, 'BH2Game');
  const from = sub ? `${src}/${sub}` : src;
  if (!find(from, 'BH2.exe')) { console.error(`BH2.exe not found in ${from}`); process.exit(1); }
  cpSync(from, game, { recursive: true });
} else { console.error(`not found: ${src}`); process.exit(1); }
if (!existsSync(`${game}/BH2.exe`)) { console.error('BH2.exe missing after copy'); process.exit(1); }

if (wine(['wineboot', '-u'], game, root) !== 0) { console.error('wineboot failed'); process.exit(1); }
console.log('ready: node scripts/wine-play.mjs [level]');
