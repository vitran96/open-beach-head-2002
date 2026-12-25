#!/usr/bin/env node
// Generate THIRD-PARTY-LICENSES.txt: the real license texts of the libraries a build links (ADR-0016).
// Texts are cut from the fetched raylib 5.5 sources (out/build*/_deps/raylib-src; cloned to out/deps if absent) and from the
// installed toolchains; nothing is typed in from memory except the standard MIT body used for qoi/qoa (their headers carry only an SPDX tag).
// Usage: node scripts/licenses.mjs [OUT_FILE]      (default out/THIRD-PARTY-LICENSES.txt)
// Library use: import { emitLicenses } from './licenses.mjs'; emitLicenses(dir) writes LICENSE + THIRD-PARTY-LICENSES.txt into dir.
import { spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, realpathSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
export const ASSET_NOTICE = 'Game assets included in this build (images, models, sounds, levels) are NOT owned by the author of this software; they remain the property of their respective owners. The MIT license applies to the source code only.';

function raylibSrc() {
  for (const d of readdirSync(`${root}/out`).filter(n => n.startsWith('build')).sort())
    if (existsSync(`${root}/out/${d}/_deps/raylib-src/LICENSE`)) return `${root}/out/${d}/_deps/raylib-src`;
  const dst = `${root}/out/deps/raylib-src`;
  if (!existsSync(`${dst}/LICENSE`)) {
    mkdirSync(`${root}/out/deps`, { recursive: true });
    const r = spawnSync('git', ['clone', '--depth', '1', '--branch', '5.5', 'https://github.com/raysan5/raylib.git', dst], { stdio: 'inherit' });
    if (r.status !== 0) throw new Error('raylib sources not found and clone failed');
  }
  return dst;
}

const strip = l => l.replace(/^\s*(\/\/+|\/\*+|\*+\/?)\s?/, '').replace(/\s*\*\/\s*$/, '');
// Lines from the (first|last) match of `start` to `end` (inclusive when endIncl; EOF block when end is null); comment markers removed.
function block(file, start, { last = false, end = null, endIncl = false } = {}) {
  const lines = readFileSync(file, 'utf8').split(/\r?\n/);
  const hits = lines.flatMap((l, i) => (start.test(l) ? [i] : []));
  if (!hits.length) throw new Error(`license start not found in ${file}: ${start}`);
  const s = last ? hits.at(-1) : hits[0];
  let e = lines.length;
  if (end) { e = lines.findIndex((l, i) => i > s && end.test(l)); if (e < 0) throw new Error(`license end not found in ${file}: ${end}`); if (endIncl) e++; }
  return lines.slice(s, e).map(strip).join('\n').replace(/\n{3,}/g, '\n\n').trim();
}
const MIT = holder => `MIT License (standard text; the upstream header carries only the SPDX tag MIT)\n\nCopyright (c) ${holder}\n\nPermission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:\n\nThe above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.\n\nTHE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.`;
const whole = f => readFileSync(f, 'utf8').trim();
const read = f => existsSync(f) ? whole(f) : null;

function emscriptenRoot() {
  const r = spawnSync('em-config', ['EMSCRIPTEN_ROOT'], { encoding: 'utf8' });
  if (!r.error && r.status === 0) return r.stdout.trim();
  const w = spawnSync('which', ['emcc'], { encoding: 'utf8' }).stdout.trim();
  return w ? path.resolve(realpathSync(w), '..', '..', 'share', 'emscripten') : null;   // nix layout: <out>/bin/emcc -> <out>/share/emscripten
}

export function sections() {
  const rl = raylibSrc(), ex = `${rl}/src/external`, S = [];
  const add = (name, applies, text) => { if (!text) throw new Error(`no license text for ${name}`); S.push({ name, applies, text }); };
  const stb = 'This software is available under 2 licenses';
  const mitEnd = /^\*\/\s*$/;
  add('raylib 5.5 (zlib/libpng; also covers its rtext/rtextures/rcore/rprand/rl_gputex sources)', 'all builds', whole(`${rl}/LICENSE`));
  add('GLFW (zlib/libpng; bundled with raylib)', 'desktop builds (Linux, Windows)', whole(`${ex}/glfw/LICENSE.md`));
  add('miniaudio (public domain or MIT-0; bundled with raylib)', 'all builds', block(`${ex}/miniaudio.h`, /^This software is available as a choice/, { last: true, end: mitEnd }));
  for (const f of ['dr_wav.h', 'dr_mp3.h', 'dr_flac.h'])
    add(`${f.replace('.h', '')} (public domain or MIT-0; bundled with raylib)`, 'all builds', block(`${ex}/${f}`, /^This software is available as a choice/, { last: true, end: mitEnd }));
  for (const f of ['stb_image.h', 'stb_image_write.h', 'stb_image_resize2.h', 'stb_truetype.h', 'stb_rect_pack.h', 'stb_vorbis.c'])
    add(`${f.replace(/\.[ch]$/, '')} (MIT or public domain; bundled with raylib)`, 'all builds', block(`${ex}/${f}`, new RegExp('^' + stb), { last: true, end: mitEnd }));
  add('msf_gif (MIT or public domain; bundled with raylib)', 'all builds', block(`${ex}/msf_gif.h`, new RegExp('^' + stb), { last: true, end: mitEnd }));
  for (const f of ['sdefl.h', 'sinfl.h']) add(`${f.replace('.h', '')} (MIT or public domain; bundled with raylib)`, 'all builds', block(`${ex}/${f}`, new RegExp('^' + stb), { end: /^```/ }));
  add('jar_xm (WTFPL; bundled with raylib; XM music)', 'all builds', block(`${ex}/jar_xm.h`, /This program is free software/, { end: /for more details\./, endIncl: true }));
  add('jar_mod (WTFPL; bundled with raylib)', 'all builds', block(`${ex}/jar_mod.h`, /This program is free software/, { end: /for more details\./, endIncl: true }));
  add('cgltf (MIT; bundled with raylib)', 'all builds', block(`${ex}/cgltf.h`, /cgltf is distributed under MIT license/, { last: true, end: /^ \*\/\s*$/ }));
  add('par_shapes (MIT; bundled with raylib)', 'all builds', block(`${ex}/par_shapes.h`, /par_shapes is distributed under the MIT license/, { last: true, end: /^\/\/ SOFTWARE\.$/, endIncl: true }));
  add('m3d (MIT; bundled with raylib)', 'all builds', block(`${ex}/m3d.h`, /Copyright \(C\) 2020 bzt/, { end: /DEALINGS IN THE SOFTWARE\./, endIncl: true }));
  add('tinyobjloader-c (MIT; bundled with raylib)', 'all builds', block(`${ex}/tinyobj_loader_c.h`, /The MIT License/, { end: /^\s*THE SOFTWARE\.\s*$/, endIncl: true }));
  add('vox_loader (MIT; bundled with raylib)', 'all builds', block(`${ex}/vox_loader.h`, /The MIT License/, { end: /^\s*THE SOFTWARE\.\s*$/, endIncl: true }));
  add('qoaplay (MIT; bundled with raylib)', 'all builds', block(`${ex}/qoaplay.c`, /LICENSE: MIT License/, { end: /SOFTWARE\.\s*$/, endIncl: true }));
  add('qoi (MIT; bundled with raylib)', 'all builds', MIT('2021, Dominic Szablewski - https://phoboslab.org'));
  add('qoa (MIT; bundled with raylib)', 'all builds', MIT('2023, Dominic Szablewski - https://phoboslab.org'));
  add('glad / Khronos platform header (MIT-style; bundled with raylib)', 'desktop builds', block(`${ex}/glad.h`, /Copyright \(c\) 2008-2018 The Khronos Group/, { end: /MATERIALS OR THE USE OR OTHER DEALINGS IN THE MATERIALS\./, endIncl: true }) + '\n\nThe glad loader code itself is dedicated to the public domain (WTFPL or CC0-1.0, per its header SPDX tag).');

  add('Comic Relief (SIL Open Font License 1.1; data/fonts/ComicRelief-Regular.ttf, list text of the front-end, SPEC-UI-072b)', 'all builds', whole(`${root}/data/fonts/OFL.txt`));

  // toolchain runtimes whose code ends up inside the shipped binary
  const gcc = '/usr/share/licenses/libgcc';
  add('GCC runtime library (libgcc, statically linked into the MinGW Windows build): GCC Runtime Library Exception', 'Windows build made with MinGW (--win)', read(`${gcc}/COPYING.RUNTIME`) + '\n\nThe exception applies to the GNU General Public License version 3, full text:\n\n' + read(`${gcc}/COPYING3`));
  add('mingw-w64 runtime and winpthreads (statically linked into the MinGW Windows build)', 'Windows build made with MinGW (--win)',
    'Notice: the binary contains parts of the mingw-w64 C runtime (public domain and ZPL-2.1 licensed files) and of winpthreads (BSD-style/MIT-style licence). The licence files ship with the mingw-w64 sources (COPYING.MinGW-w64-runtime.txt, mingw-w64-libraries/winpthreads/COPYING) at https://www.mingw-w64.org/ and are not available offline in this build environment; consult them there.');
  add('Microsoft Visual C++ runtime (statically linked into the --msvc Windows build)', 'Windows build made with clang-cl against the Windows SDK (--msvc)',
    'Notice: the --msvc binary links the Microsoft Visual C++ runtime and Windows SDK import libraries (obtained by xwin under the Microsoft Software License Terms accepted at splat time). Those terms govern the runtime; they are not redistributed here.');
  add('GNU C library (dynamically linked by the Linux build; not bundled)', 'Linux build', `The Linux binary loads the system's glibc (LGPL-2.1-or-later) dynamically; no glibc code is distributed in this package. See the licence files of your distribution (for example /usr/share/licenses/glibc).`);
  const zig = spawnSync('mise', ['where', 'zig'], { cwd: root, encoding: 'utf8' }).stdout?.trim();
  add('Zig compiler runtime (MIT; compiler-rt parts linked into the portable Linux build)', 'Linux build made with zig cc (--linux)', read(`${zig}/LICENSE`));
  const e = emscriptenRoot();
  if (e) {
    add('Emscripten (MIT and University of Illinois/NCSA; runtime JS glue and system libraries in the web build)', 'web builds', whole(`${e}/LICENSE`));
    add('musl libc (MIT; part of the Emscripten wasm runtime)', 'web builds', whole(`${e}/system/lib/libc/musl/COPYRIGHT`));
    add('LLVM libc++ (Apache-2.0 with LLVM Exception; part of the Emscripten wasm runtime)', 'web builds', whole(`${e}/system/lib/libcxx/LICENSE.TXT`));
    add('LLVM compiler-rt (Apache-2.0 with LLVM Exception; part of the Emscripten wasm runtime)', 'web builds', whole(`${e}/system/lib/compiler-rt/LICENSE.TXT`));
    add('dlmalloc/emmalloc allocators (public domain / MIT; part of the Emscripten wasm runtime)', 'web builds', 'dlmalloc by Doug Lea is released to the public domain (http://creativecommons.org/publicdomain/zero/1.0/); emmalloc is part of Emscripten and covered by its MIT/NCSA licence above.');
  } else throw new Error('emscripten not found (run inside `nix develop`): web licence texts are required');
  return S;
}

export function render() {
  const bar = '='.repeat(78);
  const parts = [`THIRD-PARTY LICENSES — Open Beach Head 2002\n\n${ASSET_NOTICE}\n\nThe source code of Open Beach Head 2002 is licensed under the MIT license (file LICENSE). The libraries below are linked into or distributed with some or all builds; each section says which. Texts were taken from the library sources or toolchain installs used for the build.`];
  for (const s of sections()) parts.push(`${bar}\n${s.name}\nApplies to: ${s.applies}\n${bar}\n\n${s.text}`);
  return parts.join('\n\n') + '\n';
}

// Write LICENSE + THIRD-PARTY-LICENSES.txt into dir (every build/package output carries them).
export function emitLicenses(dir) {
  mkdirSync(dir, { recursive: true });
  copyFileSync(`${root}/LICENSE`, `${dir}/LICENSE`);
  const cache = `${root}/out/THIRD-PARTY-LICENSES.txt`;
  if (!existsSync(cache)) {   // emcc (web texts) lives in the nix shell: re-run the generator there when it is not on PATH
    const r = spawnSync('which', ['emcc']).status === 0 ? null : spawnSync('nix', ['develop', '--offline', '-c', process.execPath, fileURLToPath(import.meta.url)], { stdio: 'inherit' });
    if (!r) writeFileSync(cache, render()); else if (r.status !== 0) throw new Error('licence generation failed');
  }
  copyFileSync(cache, `${dir}/THIRD-PARTY-LICENSES.txt`);
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const out = path.resolve(process.argv[2] || `${root}/out/THIRD-PARTY-LICENSES.txt`);
  mkdirSync(path.dirname(out), { recursive: true });
  writeFileSync(out, render());
  console.log(`wrote ${out}`);
}
