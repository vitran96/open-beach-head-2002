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
