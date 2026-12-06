#!/usr/bin/env node
// PreToolUse guard for Bash commands (Claude and Antigravity payloads).
// Denies: wine-wide pkill, uncapped ninja/cmake --build/make, git commit/push.
import { pathToFileURL } from 'node:url';

const JOBS_OK = (n) => n >= 1 && n <= 4;

function judge(seg) {
  const t = seg.trim().replace(/^(\w+=\S*\s+)+/, '');
  const tok = t.split(/\s+/).map((x) => x.replace(/^["']|["']$/g, ''));
  const [head] = tok;

  if (head === 'pkill') {
    const hasF = tok.some((x) => /^-[a-zA-Z]*f[a-zA-Z]*$/.test(x) || x === '--full');
    const pattern = tok.slice(1).find((x) => !x.startsWith('-')) ?? '';
    if (hasF && pattern.startsWith('wine') && !pattern.startsWith('wineserver')) {
      return 'pkill -f wine* kills unrelated wine processes; use `pkill -x obh` or `pkill -f wineserver`.';
    }
    return null;
  }

  if (head === 'ninja' || (head === 'cmake' && tok[1] === '--build')) {
    const m = t.match(/(?:^|\s)-j\s*(\d+)(?=\s|$)/) ?? t.match(/--parallel(?:\s+|=)(\d+)(?=\s|$)/);
    if (m && JOBS_OK(Number(m[1]))) return null;
    return 'Use `node scripts/build.mjs` (max 4 jobs): ninja / cmake --build must pass -j1..-j4.';
  }

  if (head === 'make') {
    for (let i = 1; i < tok.length; i++) {
      const jm = tok[i].match(/^-j(\d*)$/) ?? tok[i].match(/^--jobs(?:=(\d*))?$/);
      if (!jm && tok[i] !== '-j') continue;
      const n = tok[i] === '-j' ? tok[i + 1] ?? '' : jm[1] ?? '';
      if (!/^\d+$/.test(n) || !JOBS_OK(Number(n))) {
        return 'make -j must be capped at 4: use -j1..-j4, or `node scripts/build.mjs`.';
      }
    }
    return null;
  }

  if (head === 'git') {
    let i = 1;
    while (i < tok.length && tok[i].startsWith('-')) i += (tok[i] === '-C' || tok[i] === '-c') ? 2 : 1;
    if (tok[i] === 'commit' || tok[i] === 'push') {
      return 'Use jj instead of git commit/push: `jj commit -m ...`, `jj git push`.';
    }
  }
  return null;
}

export function check(cmd) {
  for (const seg of cmd.split(/;|&&|\|\||\||\n/)) {
    if (!seg.trim()) continue;
    const reason = judge(seg);
    if (reason) return reason;
  }
  return null;
}

if (import.meta.url === pathToFileURL(process.argv[1] ?? '').href) {
  let raw = '';
  for await (const chunk of process.stdin) raw += chunk;
  let payload;
  try {
    payload = JSON.parse(raw);
  } catch {
    process.exit(0); // fail open
  }
  const claudeCmd = payload?.tool_input?.command;
  const agCmd = payload?.toolCall?.args?.CommandLine;
  const cmd = claudeCmd ?? agCmd;
  if (typeof cmd !== 'string' || !cmd) process.exit(0);
  const reason = check(cmd);
  if (!reason) process.exit(0);
  if (claudeCmd === undefined && typeof agCmd === 'string') {
    process.stdout.write(JSON.stringify({ decision: 'deny', reason }) + '\n');
  } else {
    process.stderr.write(reason + '\n');
    process.exitCode = 2;
  }
}
