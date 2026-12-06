#!/usr/bin/env node
// Claude Code / Antigravity Stop hook: block once if the repo has uncommitted changes or
// leftover game processes. stop_hook_active (Claude) or continuationActive (Antigravity)
// from the payload prevents loops; Antigravity gets decision "continue" instead of "block".
import { readFileSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { pathToFileURL } from 'node:url';

const REASON =
  'Uncommitted changes and/or leftover processes. Commit after ponytail-review, ' +
  'or say why not; kill or report leftover processes (obh, wineserver).';

export function shape(ag, reason) {
  return { decision: ag ? 'continue' : 'block', reason };
}

export function decide({ stopHookActive, diffStat, procs }) {
  if (stopHookActive) return null;
  const dirty = typeof diffStat === 'string' && diffStat.trim() !== '' && !/^0 files changed/m.test(diffStat); // jj prints '0 files changed' on a clean tree
  const leftover = Array.isArray(procs) && procs.length > 0;
  if (!dirty && !leftover) return null;
  return (
    `${REASON}\n\ndiffStat:\n${dirty ? diffStat.trimEnd() : '(none)'}` +
    `\n\nprocs:\n${leftover ? procs.join('\n') : '(none)'}`
  );
}

// Fail open: any error running a tool means "nothing found".
function run(cmd, args, cwd) {
  const r = spawnSync(cmd, args, { cwd, encoding: 'utf8', timeout: 10000 });
  return r.error || r.status !== 0 ? '' : r.stdout;
}

function findProcs(cwd) {
  const out = [];
  for (const name of ['obh', 'wineserver']) {
    // pgrep exits 1 when nothing matches; run() returns '' for that.
    for (const pid of run('pgrep', ['-x', name], cwd).split('\n')) {
      if (pid.trim()) out.push(`${name} (pid ${pid.trim()})`);
    }
  }
  return out;
}

function main() {
  let payload;
  try {
    payload = JSON.parse(readFileSync(0, 'utf8'));
  } catch {
    process.exit(0);
  }
  const ag = payload?.hookEventName === 'Stop' || 'continuationActive' in Object(payload);
  const cwd =
    ag && typeof payload.cwd === 'string'
      ? payload.cwd
      : process.env.CLAUDE_PROJECT_DIR || process.cwd();
  const reason = decide({
    stopHookActive: ag ? payload.continuationActive === true : payload?.stop_hook_active === true,
    diffStat: run('jj', ['diff', '--stat'], cwd),
    procs: findProcs(cwd),
  });
  if (reason) {
    process.stdout.write(JSON.stringify(shape(ag, reason)) + '\n');
  }
  process.exit(0);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  main();
}
