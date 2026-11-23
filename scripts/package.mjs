#!/usr/bin/env node
// Build Release and zip the game: binary + README + docs + extract script. NO game assets (CLAUDE.md rule 2).
// Usage: node scripts/package.mjs [--win]   -> out/dist/obh-<rev>-<linux|windows>.zip  (--win = MinGW cross build, see build.mjs)
import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readdirSync, rmSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const win = process.argv.includes('--win');
const sh = (cmd, args, o = {}) => spawnSync(cmd, args, { cwd: root, encoding: 'utf8', ...o });
const build = sh('node', ['scripts/build.mjs', ...(win ? ['--win'] : [])], { stdio: 'inherit', env: { ...process.env, BUILD_TYPE: 'Release', OBH_DEV: 'OFF' } });
if (build.status !== 0) process.exit(build.status ?? 1);   // OBH_DEV=OFF: no cheat menu or control channel in packages (SPEC-DEBUG-001). Debug dir out/build is reused for the host: reconfigured as Release

const rev = (sh('jj', ['log', '-r', '@-', '--no-graph', '-T', 'commit_id.short()']).stdout || 'dev').trim() || 'dev';
const name = `obh-${rev}-${win ? 'windows' : 'linux'}`, stage = `${root}/out/dist/${name}`;
rmSync(stage, { recursive: true, force: true });
mkdirSync(`${stage}/docs`, { recursive: true });
const exe = `${root}/out/${win ? 'build-win/obh.exe' : 'build/obh'}`;
if (!existsSync(exe)) { console.error(`missing ${exe}`); process.exit(1); }
cpSync(exe, `${stage}/${path.basename(exe)}`);
cpSync(`${root}/README.md`, `${stage}/README.md`);
for (const f of readdirSync(`${root}/docs`)) if (f.endsWith('.md')) cpSync(`${root}/docs/${f}`, `${stage}/docs/${f}`);
mkdirSync(`${stage}/scripts`); cpSync(`${root}/scripts/extract-assets.mjs`, `${stage}/scripts/extract-assets.mjs`);
const zip = `${root}/out/dist/${name}.zip`;
rmSync(zip, { force: true });
const r = sh('cmake', ['-E', 'tar', 'cf', zip, '--format=zip', name], { cwd: `${root}/out/dist`, stdio: 'inherit' });
if (r.status !== 0) process.exit(r.status ?? 1);
console.log(`packaged ${zip}`);
