#!/usr/bin/env node
// Run the game from the nix dev shell. On non-NixOS hosts the nix raylib cannot find the system Mesa/EGL
// drivers, so point it at them (Fedora paths; harmless elsewhere). Usage: node scripts/run.mjs [obh args]
import { spawnSync } from 'node:child_process';
import { accessSync, constants, existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const obh = `${root}/out/build/obh`;
const exec = (cmd, args, opts = {}) => {
  const r = spawnSync(cmd, args, { stdio: 'inherit', ...opts });
  if (r.error) { console.error(r.error.message); process.exit(1); }
  return r.status ?? 1;
};
try { accessSync(obh, constants.X_OK); } catch {
  const s = exec('node', [`${root}/scripts/build.mjs`]); if (s) process.exit(s);
}
const glenv = existsSync('/usr/lib64/libEGL_mesa.so.0')
  ? ['LD_LIBRARY_PATH=/usr/lib64', '__EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json'] : [];
// env vars go inside the shell: LD_LIBRARY_PATH on the outer command would break nix itself
process.exit(exec('nix', ['develop', '--offline', '-c', 'env', ...glenv, obh, ...process.argv.slice(2)], { cwd: root }));
