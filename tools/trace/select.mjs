// Which scenarios a run takes, and their level texts put in place for both games (tools/trace/report.mjs, shotpair.mjs).
import { execFileSync } from 'node:child_process';
import path from 'node:path';
import fs from 'node:fs';
import { dropStubs } from '../../scripts/trace/run-ours.mjs';

// SCENARIO=a,b names them; unset runs every scenario except noDefault ones (those run on the original only when named).
export function selectScenarios(scenarios, env) {
  return env ? env.split(',') : Object.keys(scenarios).filter((n) => !scenarios[n].noDefault);
}

// Writes each scenario's level text into copyDir. A path is backed up only the first time it is written, so a second
// scenario that shares the number cannot back up the first one's text (restore must give the shipped text back).
export function writeLevelTexts(names, scenarios, copyDir, backups, io = fs) {
  for (const sc of names.map((n) => scenarios[n])) {
    const cp = path.join(copyDir, `Level_${sc.levelNo}`);
    if (!backups.has(cp) && io.existsSync(cp)) backups.set(cp, io.readFileSync(cp));
    io.writeFileSync(cp, sc.text);
  }
}

// Writes the scenario levels ONLY to out/trace/game-copy/BH2Game/ (original) and out/trace/scenarios/ (ours, as BH_ASSET_DIR), never out/wine/game/.
// restore() gives game-copy its shipped texts back; it also runs on SIGINT/SIGTERM.
export function stageScenarios(names, scenarios) {
  const wineDir = path.resolve('out/wine/game/BH2Game'), copyDir = path.resolve('out/trace/game-copy/BH2Game'), scenDir = path.resolve('out/trace/scenarios');
  if (!fs.existsSync(copyDir)) {
    execFileSync('node', ['tools/bh2-probe/run.mjs', '--level', '1', '--ticks', '1', '--seed', '1', '--recopy'], { stdio: 'inherit' });
  }
  fs.mkdirSync(scenDir, { recursive: true });
  dropStubs(scenDir);   // before the links below are made: a level change must load the shipped level (L101)
  for (const f of fs.readdirSync(wineDir)) {
    const dst = path.join(scenDir, f);
    if (!fs.existsSync(dst)) fs.symlinkSync(path.join(wineDir, f), dst);
  }
  const backups = new Map();
  const restore = () => { for (const [p, buf] of backups) fs.writeFileSync(p, buf); backups.clear(); };
  for (const sig of ['SIGINT', 'SIGTERM']) process.once(sig, () => { restore(); process.exit(130); });
  writeLevelTexts(names, scenarios, copyDir, backups);
  for (const sc of names.map((n) => scenarios[n])) {
    const sp = path.join(scenDir, `Level_${sc.levelNo}`);
    try { fs.unlinkSync(sp); } catch {}
    fs.writeFileSync(sp, sc.text);
  }
  return { copyDir, scenDir, restore };
}
