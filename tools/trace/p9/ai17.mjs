#!/usr/bin/env node
// AI-17: soldier-thrown grenades, ours vs original. Per grenade: birth tick, last active tick, last position.
// node tools/trace/p9/ai17.mjs --ours out/trace/lvl-4-s1/ours.json [--orig out/trace/lvl-4-s1/extra.bin]   exit 1 on any mismatch or missing original record.
// --orig defaults to extra.bin next to ours.json. --help prints this. Matching: same birth tick, then index among grenades born on that tick.
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { openExtra } from './lib.mjs';

export const TOL = 1;   // position tolerance, units

const dist = (a, b) => Math.hypot(...a.map((c, k) => c - b[k]));
const fmt = (p) => p.map((c) => c.toFixed(3)).join(' ');

// Ours: one record per run of consecutive active ticks in one grenade slot. end = last active tick.
export function oursGrenades(j) {
  const open = new Map(), out = [];
  for (const row of j.trace) {
    const now = new Map((row.entities ?? []).filter((e) => e.kind === 'grenade' && e.active).map((e) => [e.slot, e]));
    for (const [slot, g] of open) if (!now.has(slot)) { out.push(g); open.delete(slot); }
    for (const [slot, e] of now) {
      const g = open.get(slot) ?? { slot, birth: row.tick };
      g.end = row.tick; g.pos = e.pos; open.set(slot, g);
    }
  }
  out.push(...open.values());
  return out.sort((a, b) => a.birth - b.birth || a.slot - b.slot);
}

// Original: the same run rule over the 8 grenade rows of each extra.bin record (v2 section). null when the file has no grenade section (v1).
export function origGrenades(X) {
  if (X.version < 2) return null;
  const open = new Map(), out = [];
  for (let t = 0; t < X.n; t++) {
    const now = new Set();
    for (const row of X.grenades(X.rec(t))) {
      if (!row.active) continue;
      now.add(row.slot);
      const g = open.get(row.slot) ?? { slot: row.slot, birth: t };
      g.end = t; g.pos = row.pos; open.set(row.slot, g);
    }
    for (const [slot, g] of open) if (!now.has(slot)) { out.push(g); open.delete(slot); }
  }
  out.push(...open.values());
  return out.sort((a, b) => a.birth - b.birth || a.slot - b.slot);
}

// One row per our grenade (and per unmatched original one). pass = same end tick and position within TOL.
export function compare(orig, ours) {
  const byBirth = new Map();
  for (const g of orig) byBirth.set(g.birth, [...(byBirth.get(g.birth) ?? []), g]);
  const seen = new Map(), rows = [];
  for (const u of ours) {
    const k = seen.get(u.birth) ?? 0; seen.set(u.birth, k + 1);
    const o = byBirth.get(u.birth)?.[k] ?? null;
    rows.push({ o, u, pass: !!o && o.end === u.end && dist(o.pos, u.pos) <= TOL });
  }
  for (const [b, list] of byBirth) for (let k = seen.get(b) ?? 0; k < list.length; k++) rows.push({ o: list[k], u: null, pass: false });
  return rows;
}

const cell = (g) => (g ? `${g.birth},${g.end},[${fmt(g.pos)}]` : 'none');

export function table(rows) {
  const lines = ['grenade | orig birth,end,pos | ours birth,end,pos | result'];
  rows.forEach((r, i) => {
    const label = `#${i + 1} @${(r.u ?? r.o).birth}`;
    lines.push(`${label} | ${cell(r.o)} | ${cell(r.u)} | ${r.pass ? 'PASS' : 'FAIL'}`);
  });
  return lines.join('\n');
}

const USAGE = 'node tools/trace/p9/ai17.mjs --ours <ours.json> [--orig <extra.bin>]   (--help: this text)';

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const argv = process.argv.slice(2);
  if (argv.includes('--help')) { console.log(USAGE); process.exit(0); }
  const file = argv.includes('--ours') ? argv[argv.indexOf('--ours') + 1] : null;
  if (!file) { console.error(USAGE); process.exit(2); }
  const origFile = argv.includes('--orig') ? argv[argv.indexOf('--orig') + 1] : path.join(path.dirname(file), 'extra.bin');
  const ours = oursGrenades(JSON.parse(fs.readFileSync(file, 'utf8')));
  let orig = null;
  if (fs.existsSync(origFile)) {
    const X = openExtra(origFile);
    try { orig = origGrenades(X); } finally { X.close(); }
  }
  if (!orig) {
    console.log(table(ours.map((u) => ({ o: null, u, pass: false }))));
    console.log(`original grenades: not recorded (no grenade section in ${origFile}); every row FAILs`);
    console.log(`ours grenades: ${ours.length}`);
    process.exitCode = 1;
  } else {
    const rows = compare(orig, ours);
    console.log(table(rows));
    console.log(`original grenades: ${orig.length}, ours grenades: ${ours.length}, failing rows: ${rows.filter((r) => !r.pass).length}`);
    process.exitCode = rows.every((r) => r.pass) ? 0 : 1;
  }
}
