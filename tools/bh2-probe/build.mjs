#!/usr/bin/env node
// Builds the Windows i686 launcher (launch.exe) and probe (probe.dll) into out/bh2-probe, with clang + lld, no CRT.
// Run: node tools/bh2-probe/build.mjs (re-enters `nix develop --offline` when clang is not on PATH).
import { spawnSync } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { ensureToolchain } from '../../scripts/lib.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
process.chdir(root);
ensureToolchain(fileURLToPath(import.meta.url), process.argv.slice(2), 'clang');

const src = 'tools/bh2-probe', out = 'out/bh2-probe';
mkdirSync(out, { recursive: true });
const run = (cmd, args) => {
  const r = spawnSync(cmd, args, { stdio: 'inherit' });
  if (r.status !== 0) process.exit(r.status ?? 1);
};
const cc = ['--target=i686-pc-windows-msvc', '-nostdlib', '-fuse-ld=lld', '-fno-stack-protector', '-ffreestanding', '-O1'];

for (const dll of ['kernel32', 'user32']) run('llvm-dlltool', ['-m', 'i386', '-k', '-d', `${src}/${dll}.def`, '-l', `${out}/${dll}.lib`]);
const dbg = process.env.BH_PROBE_DEBUG === '1' ? ['-DPROBE_DEBUG'] : [];
run('clang', [...cc, ...dbg, '-shared', `${src}/probe.c`, '-o', `${out}/probe.dll`, `${out}/kernel32.lib`, '-Xlinker', '/entry:DllMain@12']);
run('clang', [...cc, '-Xlinker', '/subsystem:console', `${src}/launch.c`, '-o', `${out}/launch.exe`, `${out}/kernel32.lib`, '-Xlinker', '/entry:launch_start']);
