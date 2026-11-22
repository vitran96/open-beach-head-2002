#!/usr/bin/env node
// Status line + limit watchdog. Reads Claude Code status JSON on stdin (wired in .claude/settings.json).
// Writes out/session/limits.json; at <=10% left (5h) or <=5% left (weekly) writes a RESUME file.
// Usage: node scripts/statusline.mjs < status.json
import { execSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const dir = `${root}/out/session`;
mkdirSync(dir, { recursive: true });
let d = {};
try { d = JSON.parse(readFileSync(0, 'utf8')) ?? {}; } catch {}
const r = d.rate_limits ?? {};
const g = (k) => r[k]?.used_percentage ?? '-';
const h5 = g('five_hour'), d7 = g('seven_day'), sid = d.session_id ?? '?';
const p2 = (n) => String(n).padStart(2, '0');
const now = new Date();
const stamp = `${now.getFullYear()}${p2(now.getMonth() + 1)}${p2(now.getDate())}`;
const hms = `${p2(now.getHours())}${p2(now.getMinutes())}${p2(now.getSeconds())}`;
const off = -now.getTimezoneOffset(), a = Math.abs(off);   // like `date -Is`
const iso = `${stamp.replace(/(\d{4})(\d\d)(\d\d)/, '$1-$2-$3')}T${p2(now.getHours())}:${p2(now.getMinutes())}:${p2(now.getSeconds())}${off < 0 ? '-' : '+'}${p2(Math.floor(a / 60))}:${p2(a % 60)}`;
writeFileSync(`${dir}/limits.json`,
  `{"ts":"${iso}","session":"${sid}","five_hour_used":"${h5}","weekly_used":"${d7}"}\n`);
let low = '';
if (h5 !== '-' && h5 >= 90) low = `5h window at ${h5}% used (<=10% left)`;
if (d7 !== '-' && d7 >= 95) low = `${low ? low + '; ' : ''}weekly at ${d7}% used (<=5% left)`;
const mark = `${dir}/.alerted-${stamp}${p2(now.getHours())}`;
if (low && !existsSync(mark)) {
  writeFileSync(mark, '');
  const f = `${dir}/RESUME-${stamp}-${hms}.md`;
  const sh = (c) => { try { return execSync(c, { cwd: root, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }); } catch (e) { return `${e.stdout ?? ''}${e.stderr ?? ''}`; } };
  const head = (s, n) => s.split('\n').slice(0, n).join('\n');
  const state = existsSync(`${dir}/STATE.md`) ? readFileSync(`${dir}/STATE.md`, 'utf8') : '(none yet)\n';
  writeFileSync(f, [`# RESUME — ${iso}`, '', `Trigger: ${low}`, `Session: ${sid}`, '', '## How to resume',
    `1. Open Claude Code in ${root}. 2. Read CLAUDE.md, out/session/STATE.md, spec/ROADMAP.md.`,
    '3. Continue the first unchecked task in STATE.md. Limits reset; check out/session/limits.json.', '',
    '## VCS state (jj)', head(sh('jj st 2>&1'), 30).trimEnd(), head(sh('jj log -n 5 2>&1'), 20).trimEnd(), '',
    '## STATE.md', state.replace(/\n$/, ''), ''].join('\n'));
  copyFileSync(f, `${dir}/RESUME-LATEST.md`);
}
console.log(`5h:${h5}% wk:${d7}%${low ? ' ⚠ LIMIT LOW' : ''}`);
