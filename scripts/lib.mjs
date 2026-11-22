// Shared helpers for scripts: use the tools on PATH (native build), else fall back to the project's nix shell.
import { spawnSync } from 'node:child_process';

export const has = (cmd, arg = '--version') => !spawnSync(cmd, [arg], { stdio: 'ignore' }).error;
// Re-run `node <script> <args>` inside `nix develop` when cmake is not on PATH but nix is (this repo's Linux dev setup).
export function ensureToolchain(script, args) {
  if (has('cmake') || !has('nix') || process.env.BH_IN_NIX) return;
  const r = spawnSync('nix', ['develop', '--offline', '-c', process.execPath, script, ...args],
    { stdio: 'inherit', env: { ...process.env, BH_IN_NIX: '1' } });
  process.exit(r.status ?? 1);
}

// Run a Windows program under Wine with the project's prefix. Wine on PATH is used as is; otherwise the nix shell's Wine,
// which needs host Mesa via LD_LIBRARY_PATH set inside the shell only (set outside it crashes nix itself).
export function wine(args, cwd, root) {
  const env = { ...process.env, WINEPREFIX: `${root}/out/wine/prefix`, WINEDEBUG: process.env.WINEDEBUG ?? '-all' };
  const cmd = has('wine') ? ['wine', ...args]
    : ['nix', 'develop', '--offline', root, '-c', 'env', 'LD_LIBRARY_PATH=/usr/lib64', `WINEPREFIX=${env.WINEPREFIX}`, `WINEDEBUG=${env.WINEDEBUG}`, 'wine', ...args];
  return spawnSync(cmd[0], cmd.slice(1), { cwd, env, stdio: 'inherit' }).status ?? 1;
}
