#!/usr/bin/env node
// Configure + build the host platform with capped parallelism (ADR-0004).
// Usage: node scripts/build.mjs   (env: BH_JOBS default 4, capped at 5; BUILD_TYPE default Debug; SANITIZE=1 -> ASAN+UBSAN build in out/build-asan)
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const jobs = Math.min(Number(process.env.BH_JOBS || 4), 5);
const run = (...args) => {
  const r = spawnSync(args[0], args.slice(1), { stdio: 'inherit' });
  if (r.status !== 0) process.exit(r.status ?? 1);
};
const san = process.env.SANITIZE === '1', dir = `${root}/out/${san ? 'build-asan' : 'build'}`;
const sanFlags = '-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined';
run('cmake', '-S', root, '-B', dir, '-G', 'Ninja', ...(san ? [`-DCMAKE_C_FLAGS=${sanFlags}`, `-DCMAKE_EXE_LINKER_FLAGS=${sanFlags}`] : []),
  `-DCMAKE_BUILD_TYPE=${process.env.BUILD_TYPE || 'Debug'}`, '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON');
run('cmake', '--build', dir, '-j', String(jobs));
