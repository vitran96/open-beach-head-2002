// Pure part of tools/trace/report.mjs: which scenarios a run takes, and the level-text writes with their backups.
import path from 'node:path';
import fs from 'node:fs';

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
