#!/usr/bin/env node
// Extract game files from the user's own ISO (or copy from an installed game folder) into out/assets.
// Usage: node scripts/extract-assets.mjs [ISO_OR_DIR] [DEST]   (default: out/BEACHHEAD2002.iso -> out/assets)
import { spawnSync } from 'node:child_process';
import { cpSync, mkdirSync, statSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { sevenZip } from './lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const src = process.argv[2] || `${root}/out/BEACHHEAD2002.iso`;
const dest = process.argv[3] || `${root}/out/assets`;
mkdirSync(dest, { recursive: true });
const st = statSync(src, { throwIfNoEntry: false });
if (st?.isDirectory()) cpSync(src, dest, { recursive: true });
else if (st?.isFile()) {
  const r = spawnSync(sevenZip(), ['x', '-y', `-o${dest}`, src], { stdio: ['ignore', 'ignore', 'inherit'] });
  if (r.status !== 0) { console.error('7-zip failed'); process.exit(r.status ?? 1); }
} else { console.error(`not found: ${src}`); process.exit(1); }
console.log(`extracted to ${dest} (gitignored; do not commit)`);
