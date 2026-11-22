#!/usr/bin/env node
// Play the ORIGINAL game under Wine (after scripts/wine-setup.mjs). Usage: node scripts/wine-play.mjs [level 1-99]
// BH2.exe takes its level from line 1 of BeachheadIn (the launcher normally writes it); other lines mirror the launcher defaults.
import { existsSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { wine } from './lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const game = `${root}/out/wine/game`;
if (!existsSync(`${game}/BH2.exe`)) { console.error('run: node scripts/wine-setup.mjs [ISO_OR_DIR] first'); process.exit(1); }
const level = Number(process.argv[2] ?? 1);
if (!Number.isInteger(level) || level < 1 || level > 99) { console.error('level must be 1-99'); process.exit(1); }
writeFileSync(`${game}/BeachheadIn`, `${level}\r\n800\r\n1\r\n0\r\n1\r\n16\r\n`);
process.exit(wine(['BH2.exe'], game, root));
