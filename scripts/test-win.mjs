#!/usr/bin/env node
// Run the MinGW cross build (out/build-win, see `build.mjs --win`) under Wine: ctest, then a headless render.
// The nix wine finds no GL by itself; LD_LIBRARY_PATH=/usr/lib64 exposes the Fedora host Mesa (harmless elsewhere).
// Usage: node scripts/test-win.mjs
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const env = ['WINEPREFIX=' + root + '/out/wineprefix', 'WINEDEBUG=-all', 'WINEDLLOVERRIDES=mscoree,mshtml=d', 'LD_LIBRARY_PATH=/usr/lib64'];
const sh = (cmd) => spawnSync('nix', ['develop', '-c', 'env', ...env, 'sh', '-c', cmd], { cwd: root, stdio: 'inherit' }).status ?? 1;
const a = sh('ctest --test-dir out/build-win --output-on-failure --timeout 120');
const b = sh('timeout 120 wine out/build-win/obh.exe --headless-check');   // needs assets in out/assets
process.exit(a || b);
