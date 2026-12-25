#!/usr/bin/env node
// Build Release and zip the game: binary + README + docs + extract script + LICENSE/THIRD-PARTY-LICENSES.txt + assets.
// The source repo never holds assets, but a build output may bundle them (ADR-0017): --with-assets (default) copies the runtime set from
// BH_ASSET_DIR / out/assets into <package>/assets; missing assets -> warning and a package without them; --no-assets skips them.
// Usage: node scripts/package.mjs [--win] [--no-assets]   -> out/dist/obh-<rev>-<linux|windows>.zip  (--win = the MSVC build, `build.mjs --msvc`: Windows releases are never MinGW; default = the portable Linux build, `build.mjs --linux`)
import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import { copyAssets, ensureToolchain, haveAssets, helpOnly } from './lib.mjs';
import { emitLicenses } from './licenses.mjs';
helpOnly(import.meta.url);

ensureToolchain(fileURLToPath(import.meta.url), process.argv.slice(2));   // cmake -E tar zips the package
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const win = process.argv.includes('--win');
const sh = (cmd, args, o = {}) => spawnSync(cmd, args, { cwd: root, encoding: 'utf8', ...o });
const build = sh('node', ['scripts/build.mjs', win ? '--msvc' : '--linux'], { stdio: 'inherit', env: { ...process.env, BUILD_TYPE: 'Release', OBH_DEV: 'OFF' } });
if (build.status !== 0) process.exit(build.status ?? 1);   // OBH_DEV=OFF: no cheat menu or control channel in packages (SPEC-DEBUG-001).

const rev = (sh('jj', ['log', '-r', '@-', '--no-graph', '-T', 'commit_id.short()']).stdout || 'dev').trim() || 'dev';
const name = `obh-${rev}-${win ? 'windows' : 'linux'}`, stage = `${root}/out/dist/${name}`;
rmSync(stage, { recursive: true, force: true });
mkdirSync(`${stage}/docs`, { recursive: true });
const exe = `${root}/out/${win ? 'build-msvc/obh.exe' : 'build-linux/obh'}`;
if (!existsSync(exe)) { console.error(`missing ${exe}`); process.exit(1); }
if (readFileSync(exe).includes('/nix/store')) { console.error(`${exe} points into /nix/store: it would only run on this machine (L126)`); process.exit(1); }
cpSync(exe, `${stage}/${path.basename(exe)}`);
cpSync(`${root}/README.md`, `${stage}/README.md`);
for (const f of readdirSync(`${root}/docs`)) if (f.endsWith('.md')) cpSync(`${root}/docs/${f}`, `${stage}/docs/${f}`);
mkdirSync(`${stage}/scripts`); cpSync(`${root}/scripts/extract-assets.mjs`, `${stage}/scripts/extract-assets.mjs`);
cpSync(`${root}/data/fonts`, `${stage}/fonts`, { recursive: true });   // own font (OFL), read by src/ui next to the exe (SPEC-UI-072b)
emitLicenses(stage);
if (process.argv.includes('--no-assets')) console.log('package: --no-assets, the user must supply assets (see README)');
else if (haveAssets(root)) copyAssets(root, `${stage}/assets`);
else console.warn('package: WARNING assets not found (run scripts/extract-assets.mjs or set BH_ASSET_DIR); packaging without them');
const zip = `${root}/out/dist/${name}.zip`;
rmSync(zip, { force: true });
const r = sh('cmake', ['-E', 'tar', 'cf', zip, '--format=zip', name], { cwd: `${root}/out/dist`, stdio: 'inherit' });
if (r.status !== 0) process.exit(r.status ?? 1);
console.log(`packaged ${zip}`);
