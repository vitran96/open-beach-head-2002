#!/usr/bin/env node
// Record one scenario on OURS only (no Wine): writes its level text into out/trace/scenarios (never game-copy) and
// runs recordOurs -> out/trace/lock-<name>-s<seed>/ours.json, the file the comparers in tools/trace/p9 read.
// Usage: node scripts/trace/run-ours.mjs <scenario> [--seed N]     (N >= 1, default 1; --help)
// Needs out/build/obh (node scripts/build.mjs) and out/wine/game/BH2Game (the assets are symlinked into out/trace/scenarios).
// Callers wrap it in: flock /tmp/obh-run.lock node scripts/trace/run-ours.mjs <scenario> --seed N
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { SCENARIOS, inputFor } from './scenarios.mjs';
import { recordOurs } from '../../tools/trace/ours.mjs';

const USAGE = `usage: node scripts/trace/run-ours.mjs <scenario> [--seed N]\nscenarios: ${Object.keys(SCENARIOS).join(', ')}`;

// -> { name, seed } or { help: true } or { error }
export function parseArgs(argv) {
  if (argv.includes('--help')) return { help: true };
  let seed = 1, name;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--seed') seed = Number(argv[++i]);
    else if (name === undefined) name = argv[i];
    else return { error: `unexpected argument ${argv[i]}` };
  }
  if (!Number.isInteger(seed) || seed < 1) return { error: `bad --seed ${seed}` };
  if (name === undefined) return { error: 'missing scenario' };
  return { name, seed };
}

// Regular Level_NN files (stubs of earlier scenarios) must go: a level change (tank-shot L81 -> L82) would load them. Symlinks (shipped levels) stay.
export function dropStubs(dir) {
  for (const f of fs.readdirSync(dir)) if (/^Level_\d+$/.test(f) && !fs.lstatSync(path.join(dir, f)).isSymbolicLink()) fs.rmSync(path.join(dir, f));
}

async function main(argv) {
  const args = parseArgs(argv);
  if (args.help) { console.log(USAGE); return 0; }
  if (args.error) { console.error(`${args.error}\n${USAGE}`); return 2; }
  const sc = SCENARIOS[args.name];
  if (!sc) { console.error(`unknown scenario ${args.name}\n${USAGE}`); return 2; }
  const wineDir = path.resolve('out/wine/game/BH2Game'), scenDir = path.resolve('out/trace/scenarios');
  const bin = path.resolve('out/build/obh');
  if (!fs.existsSync(bin)) { console.error(`missing ${bin}: run node scripts/build.mjs first`); return 3; }
  fs.mkdirSync(scenDir, { recursive: true });
  for (const f of fs.readdirSync(wineDir)) {   // same as report.mjs: assets come from the shipped set
    const dst = path.join(scenDir, f);
    if (!fs.existsSync(dst)) fs.symlinkSync(path.join(wineDir, f), dst);
  }
  dropStubs(scenDir);
  const lp = path.join(scenDir, `Level_${sc.levelNo}`);
  try { fs.unlinkSync(lp); } catch {}   // a symlink here would write through into out/wine/game
  fs.writeFileSync(lp, sc.text);
  const outDir = path.resolve(`out/trace/lock-${args.name}-s${args.seed}`);
  const ours = await recordOurs({ level: sc.levelNo, seed: args.seed, ticks: sc.ticks, assetDir: scenDir, outDir, input: inputFor(sc, args.seed) });
  console.log(`${args.name} seed ${args.seed}: ${ours.ticks} ticks -> ${path.join(outDir, 'ours.json')}`);
  return 0;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  process.exitCode = await main(process.argv.slice(2));
}
