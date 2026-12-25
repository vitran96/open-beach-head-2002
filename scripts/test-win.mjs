#!/usr/bin/env node
// Run a Windows build under Wine: ctest, then a headless render. Default out/build-win (MinGW, `build.mjs --win`); --msvc: out/build-msvc (the release build).
// The nix wine finds no GL by itself; LD_LIBRARY_PATH=/usr/lib64 exposes the Fedora host Mesa (harmless elsewhere).
// Usage: flock -w 900 /tmp/obh-run.lock node scripts/test-win.mjs [--msvc]
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { helpOnly, softGpuArgs } from './lib.mjs';
helpOnly(import.meta.url);

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const env = ['WINEPREFIX=' + root + '/out/wineprefix', 'WINEDEBUG=-all', 'WINEDLLOVERRIDES=mscoree,mshtml=d', 'LD_LIBRARY_PATH=/usr/lib64', ...softGpuArgs()];
const dir = process.argv.includes('--msvc') ? 'out/build-msvc' : 'out/build-win';
const sh = (cmd) => spawnSync('nix', ['develop', '-c', 'env', ...env, 'sh', '-c', cmd], { cwd: root, stdio: 'inherit' }).status ?? 1;
// one wineserver for the whole run (a restart costs ~4 s per test), stopped at the end; wine's services start before ctest, else they hold its pipe open and the first test times out; the render needs assets in out/assets
process.exit(sh(`wineserver -p; wine cmd /c exit >/dev/null 2>&1 </dev/null; ctest --test-dir ${dir} --output-on-failure --timeout 120; a=$?; timeout 120 wine ${dir}/obh.exe --headless-check; b=$?; wineserver -k; exit $((a | b))`));
