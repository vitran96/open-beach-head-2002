#!/usr/bin/env node
// Play the ORIGINAL game under Wine from the launcher/menu to the game (after scripts/wine-setup.mjs). Usage: node scripts/wine-play.mjs
import { existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { wine } from './lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const game = `${root}/out/wine/game`;
if (!existsSync(`${game}/BH2002.exe`)) { console.error('run: node scripts/wine-setup.mjs [ISO_OR_DIR] first'); process.exit(1); }
process.exit(wine(['BH2002.exe'], game, root));
