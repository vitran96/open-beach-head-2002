// Shared helpers for scripts: use the tools on PATH (native build), else fall back to the project's nix shell.
import { spawnSync } from 'node:child_process';
import { readFileSync } from 'node:fs';

// --help / -h: print the script's leading // comment block and exit, before any side effect (a missing --help once started a Wine run).
export function helpOnly(url, argv = process.argv) {
  if (!argv.includes('--help') && !argv.includes('-h')) return;
  const head = readFileSync(new URL(url), 'utf8').match(/^(?:#!.*\n)?((?:\/\/.*\n)+)/);
  console.log(head ? head[1].replace(/^\/\/ ?/gm, '').trimEnd() : 'no usage text');
  process.exit(0);
}

export const has = (cmd, arg = '--version') => !spawnSync(cmd, [arg], { stdio: 'ignore' }).error;
// 7-Zip binary: 7zz (maintained, nix _7zz), 7z (p7zip or distro), 7za, whichever is on PATH.
export const sevenZip = () => ['7zz', '7z', '7za'].find((c) => has(c, '--help')) ?? '7z';
// Re-run `node <script> <args>` inside `nix develop` when cmake is not on PATH but nix is (this repo's Linux dev setup).
export function ensureToolchain(script, args, need = 'cmake') {
  if (has(need) || !has('nix') || process.env.BH_IN_NIX) return;
  const r = spawnSync('nix', ['develop', '--offline', '-c', process.execPath, script, ...args],
    { stdio: 'inherit', env: { ...process.env, BH_IN_NIX: '1' } });
  process.exit(r.status ?? 1);
}

// Run a Windows program under Wine with the project's prefix. Wine on PATH is used as is; otherwise the nix shell's Wine,
// which needs host Mesa via LD_LIBRARY_PATH set inside the shell only (set outside it crashes nix itself).
// Wine must never touch the NVIDIA GPU: on this laptop the nouveau driver hung the whole PC (2026-11-24, 1500 'nouveau ... timeout'
// lines from explorer.exe). GL and Vulkan are forced to the CPU renderers (llvmpipe, lavapipe).
export const SOFT_GPU = { LIBGL_ALWAYS_SOFTWARE: '1', GALLIUM_DRIVER: 'llvmpipe', VK_DRIVER_FILES: '/usr/share/vulkan/icd.d/lvp_icd.x86_64.json', DRI_PRIME: '0' };
export const softGpuArgs = () => Object.entries(SOFT_GPU).map(([k, v]) => `${k}=${v}`);
export function wine(args, cwd, root) {
  const env = { ...process.env, ...SOFT_GPU, WINEPREFIX: `${root}/out/wine/prefix`, WINEDEBUG: process.env.WINEDEBUG ?? '-all' };
  const cmd = has('wine') ? ['wine', ...args]
    : ['nix', 'develop', '--offline', root, '-c', 'env', 'LD_LIBRARY_PATH=/usr/lib64', ...softGpuArgs(), `WINEPREFIX=${env.WINEPREFIX}`, `WINEDEBUG=${env.WINEDEBUG}`, 'wine', ...args];
  return spawnSync(cmd[0], cmd.slice(1), { cwd, env, stdio: 'inherit' }).status ?? 1;
}

// Runtime asset set (ADR-0017): the folders the game reads from the asset root; the rest of the ISO (installers, cabs, BH2.exe) is not needed.
import { cpSync, existsSync } from 'node:fs';
export const RUNTIME_ASSET_DIRS = ['BH2Game', 'Fichas'];
export const assetRoot = (root) => process.env.BH_ASSET_DIR || `${root}/out/assets`;
export const haveAssets = (root) => RUNTIME_ASSET_DIRS.every(d => existsSync(`${assetRoot(root)}/${d}`));
// Copy the runtime asset set to dest (original BH2.exe excluded: the game never reads it).
export function copyAssets(root, dest) {
  for (const d of RUNTIME_ASSET_DIRS) cpSync(`${assetRoot(root)}/${d}`, `${dest}/${d}`, { recursive: true, filter: s => !/[\\/]BH2\.exe$/i.test(s) });
}
