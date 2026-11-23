#!/usr/bin/env node
// Guard (ADR-0017): fails when game-asset-like files are tracked by the VCS. Builds may bundle assets; the repo never holds them.
// Usage: node scripts/check-no-assets.mjs        (also run by ctest as `no_assets`)
import { spawnSync } from 'node:child_process';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const EXT = /\.(t24|r24|tga|wav|xm|mod|mp3|ogg|bmp|pcx|avi|bik|smk|3db|3d|hmap|mmap|cab|hdr|ews|exe|dll|iso|bin|cue|sav)$/i;
const NAME = /(^|\/)(ShapeData|BeachheadIn|BeachheadOut|Level_\d\d|obh-assets[^/]*)$/i;
export const isAsset = f => EXT.test(f) || NAME.test(f);

const lists = [['jj', ['file', 'list']], ['git', ['ls-files']]];
let files = null;
for (const [c, a] of lists) { const r = spawnSync(c, a, { cwd: root, encoding: 'utf8' }); if (!r.error && r.status === 0) { files = r.stdout.split('\n').filter(Boolean); break; } }
if (!files) { console.error('check-no-assets: neither jj nor git could list files'); process.exit(2); }
console.assert(isAsset('x/Foo.T24') && isAsset('a/Level_07') && !isAsset('src/main.c'), 'isAsset self-check');
const bad = files.filter(isAsset);
if (bad.length) { console.error(`asset-like files are tracked (ADR-0017):\n  ${bad.join('\n  ')}`); process.exit(1); }
console.log(`check-no-assets: ${files.length} tracked files, none asset-like`);
