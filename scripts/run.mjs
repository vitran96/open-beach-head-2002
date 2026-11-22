#!/usr/bin/env node
// Run the game. Usage: node scripts/run.mjs [obh args]   (builds first if needed; native toolchain on PATH, else the nix shell)
// Linux+nix only: the nix raylib cannot find the host Mesa/EGL drivers, so they are pointed at (Fedora paths; harmless elsewhere).
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { ensureToolchain } from './lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const args = process.argv.slice(2);
ensureToolchain(fileURLToPath(import.meta.url), args);
const exe = () => ['obh', 'obh.exe', 'Release/obh.exe', 'Debug/obh.exe'].map((f) => `${root}/out/build/${f}`).find(existsSync);
if (!exe()) {
  const s = spawnSync(process.execPath, [`${root}/scripts/build.mjs`], { stdio: 'inherit' }).status;
  if (s || !exe()) process.exit(s || 1);
}
const env = { ...process.env };
if (process.env.BH_IN_NIX && existsSync('/usr/lib64/libEGL_mesa.so.0')) {
  env.LD_LIBRARY_PATH = '/usr/lib64'; env.__EGL_VENDOR_LIBRARY_FILENAMES = '/usr/share/glvnd/egl_vendor.d/50_mesa.json';
}
const r = spawnSync(exe(), args, { stdio: 'inherit', cwd: root, env });
if (r.error) { console.error(r.error.message); process.exit(1); }
process.exit(r.status ?? 1);
