#!/usr/bin/env node
// Configure + build the host platform with capped parallelism (ADR-0004).
// Usage: node scripts/build.mjs [--win|--msvc]   (--win: MinGW cross build into out/build-win, via `nix develop` when the cross gcc is not on PATH; env: BH_JOBS default 4, capped at 5; BUILD_TYPE default Debug; OBH_DEV=OFF drops the cheat menu/control channel (default ON); SANITIZE=1 -> ASAN+UBSAN build in out/build-asan)
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { ensureToolchain } from './lib.mjs';
import { emitLicenses } from './licenses.mjs';

ensureToolchain(fileURLToPath(import.meta.url), process.argv.slice(2));   // native cmake/ninja/cc on PATH are used as-is

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const jobs = Math.min(Number(process.env.BH_JOBS || 4), 5);
const run = (...args) => {
  const r = spawnSync(args[0], args.slice(1), { stdio: 'inherit' });
  if (r.status !== 0) process.exit(r.status ?? 1);
};
const win = process.argv.includes('--win'), msvc = process.argv.includes('--msvc');   // --msvc: clang-cl + xwin SDK (out/xwin) into out/build-msvc
const san = process.env.SANITIZE === '1', dir = `${root}/out/${msvc ? 'build-msvc' : win ? 'build-win' : san ? 'build-asan' : 'build'}`;
const wrap = (msvc ? spawnSync('clang-cl', ['--version']).error : win && spawnSync('x86_64-w64-mingw32-gcc', ['--version']).error) ? ['nix', 'develop', '-c'] : [];   // flake provides the cross gcc
const toolchain = msvc ? ['-DCMAKE_TOOLCHAIN_FILE=' + root + '/cmake/toolchains/msvc-clang-cl.cmake', '-DXWIN_DIR=' + root + '/out/xwin'] : win ? ['-DCMAKE_TOOLCHAIN_FILE=' + root + '/cmake/toolchains/mingw-w64-x86_64.cmake'] : [];
const sanFlags = '-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined';
run(...wrap, 'cmake', '-S', root, '-B', dir, '-G', 'Ninja', ...toolchain, ...(san ? [`-DCMAKE_C_FLAGS=${sanFlags}`, `-DCMAKE_EXE_LINKER_FLAGS=${sanFlags}`] : []),
  `-DCMAKE_BUILD_TYPE=${process.env.BUILD_TYPE || 'Debug'}`, `-DOBH_DEV=${process.env.OBH_DEV || 'ON'}`, '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON');
run(...wrap, 'cmake', '--build', dir, '-j', String(jobs));
emitLicenses(dir);   // every build output carries LICENSE + THIRD-PARTY-LICENSES.txt (ADR-0016)
