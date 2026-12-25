#!/usr/bin/env node
// Configure + build the host platform with capped parallelism (ADR-0004).
// Usage: node scripts/build.mjs [--win|--msvc|--linux|--web|--web-static|--all-web] [--no-assets]   (web: Emscripten build into out/build-web, packaged to out/web and/or out/web-static with assets from BH_ASSET_DIR/out/assets unless --no-assets; ADR-0018)
// --linux: portable Linux release build (zig cc from mise.toml, glibc 2.35, raylib 5.5 linked in) into out/build-linux
// Native: (--win: MinGW cross build into out/build-win, via `nix develop` when the cross gcc is not on PATH; env: BH_JOBS default 4, capped at 4; BUILD_TYPE default Debug; OBH_DEV=OFF drops the cheat menu/control channel (default ON); SANITIZE=1 -> ASAN+UBSAN build in out/build-asan)
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { existsSync } from 'node:fs';
import { ensureToolchain, haveAssets, helpOnly } from './lib.mjs';
import { packageWeb } from './web-package.mjs';
import { emitLicenses } from './licenses.mjs';
helpOnly(import.meta.url);

const wantWeb = process.argv.some(a => /^--(web|web-static|all-web)$/.test(a));
ensureToolchain(fileURLToPath(import.meta.url), process.argv.slice(2), wantWeb ? 'emcc' : 'cmake');   // native cmake/ninja/cc on PATH are used as-is

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const jobs = Math.min(Number(process.env.BH_JOBS || 4), 4);
const run = (...args) => {
  const r = spawnSync(args[0], args.slice(1), { stdio: 'inherit' });
  if (r.status !== 0) process.exit(r.status ?? 1);
};
// offline: reuse an already fetched raylib 5.5
const src = ['out/build-win', 'out/build-msvc', 'out/build-web', 'out/deps'].map(d => `${root}/${d}/${d.includes('deps') ? '' : '_deps/'}raylib-src`).find(d => existsSync(`${d}/LICENSE`));
const srcArg = src ? [`-DFETCHCONTENT_SOURCE_DIR_RAYLIB=${src}`] : [];
if (wantWeb) {
  const a = process.argv, plain = a.includes('--web') || a.includes('--all-web'), stat = a.includes('--web-static') || a.includes('--all-web');
  const bd = `${root}/out/build-web`, env = { ...process.env, EM_CACHE: `${root}/out/emcache` };   // nix's emscripten cache dir is read-only
  const sh = (...c) => { const r = spawnSync(c[0], c.slice(1), { stdio: 'inherit', env }); if (r.status !== 0) process.exit(r.status ?? 1); };
  sh('emcmake', 'cmake', '-S', root, '-B', bd, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', ...srcArg);
  sh('cmake', '--build', bd, '-j', String(jobs));
  let withAssets = !a.includes('--no-assets');
  if (withAssets && !haveAssets(root)) { console.warn('web: WARNING assets not found (run scripts/extract-assets.mjs or set BH_ASSET_DIR); building without them (import screen)'); withAssets = false; }
  const packager = `${spawnSync('em-config', ['EMSCRIPTEN_ROOT'], { encoding: 'utf8', env }).stdout.trim()}/tools/file_packager`;
  for (const [on, name, isStatic] of [[plain, 'web', false], [stat, 'web-static', true]])
    if (on) packageWeb({ root, buildDir: bd, outDir: `${root}/out/${name}`, withAssets, isStatic, packager });
  process.exit(0);
}
const win = process.argv.includes('--win'), msvc = process.argv.includes('--msvc');   // --msvc: clang-cl + xwin SDK (out/xwin) into out/build-msvc
const linux = process.argv.includes('--linux');
if (linux) process.env.ZIG_GLOBAL_CACHE_DIR = process.env.ZIG_LOCAL_CACHE_DIR = `${root}/out/zig-cache`;
const san = process.env.SANITIZE === '1', dir = `${root}/out/${linux ? 'build-linux' : msvc ? 'build-msvc' : win ? 'build-win' : san ? 'build-asan' : 'build'}`;
const wrap = (msvc ? spawnSync('clang-cl', ['--version']).error : win && spawnSync('x86_64-w64-mingw32-gcc', ['--version']).error) ? ['nix', 'develop', '-c'] : [];   // flake provides the cross gcc
const zig = () => spawnSync('mise', ['which', 'zig'], { cwd: root, encoding: 'utf8' }).stdout?.trim() || 'zig';
const toolchain = linux ? [`-DCMAKE_TOOLCHAIN_FILE=${root}/cmake/toolchains/linux-zig.cmake`, `-DOBH_ZIG=${zig()}`, ...srcArg] : msvc ? ['-DCMAKE_TOOLCHAIN_FILE=' + root + '/cmake/toolchains/msvc-clang-cl.cmake', '-DXWIN_DIR=' + root + '/out/xwin'] : win ? ['-DCMAKE_TOOLCHAIN_FILE=' + root + '/cmake/toolchains/mingw-w64-x86_64.cmake'] : [];
const sanFlags = '-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined';
run(...wrap, 'cmake', '-S', root, '-B', dir, '-G', 'Ninja', ...toolchain, ...(san ? [`-DCMAKE_C_FLAGS=${sanFlags}`, `-DCMAKE_EXE_LINKER_FLAGS=${sanFlags}`] : []),
  `-DCMAKE_BUILD_TYPE=${process.env.BUILD_TYPE || 'Debug'}`, `-DOBH_DEV=${process.env.OBH_DEV || 'ON'}`, '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON');
run(...wrap, 'cmake', '--build', dir, '-j', String(jobs));
emitLicenses(dir);   // every build output carries LICENSE + THIRD-PARTY-LICENSES.txt (ADR-0016)
