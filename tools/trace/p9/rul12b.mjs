#!/usr/bin/env node
// RUL-12 crate ring, original vs ours (scenario crate-ring: C130 level with 4 mdrops of one kind, crate shot during the level-end countdown).
// Item 1: per drop, ring key (kind*4 + ring; original slot 0x1C6 + key), spawn tick and relink tick (tick of the next drop into the same key).
// Item 2: per kind, the drop count is equal in both and at most 4 (no crate after the 4th drop of a kind).
// Item 3: a pickup restarts the level-end countdown on the same tick. Cannot be compared yet, always FAIL (see ITEM3).
// node tools/trace/p9/rul12b.mjs [--scenario crate-ring] [--seed 1] [--orig <ticks.bin>] [--ours <ours.json>]
// Defaults: out/trace/lock-<scenario>-s<seed>/ticks.bin and ours.json. Exit 0 only when items 1-3 PASS,
// 1 on mismatch or missing data, 2 on usage error. --help prints this text.
// Ours crate slots are GameEnt indexes (not 0x1C6-based), so ours ring index is the drop order per kind mod 4 (src/game/ai.c c130_drop).
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { open } from './lib.mjs';

export const RING_BASE = 0x1c6;   // original slot of ring key 0 (layout.mjs prize range 0x1c6..0x1d5)
export const JUMP = 600;          // x/z move per tick that counts as a relink (same threshold as rul12.mjs)
export const ITEM3 = 'cannot compare: extra.bin g() has no level-end countdown (shared timer 0x447D24, game.c:763) and ours trace rows carry no countdown; ticks.bin state rows hold only per-entity countdown';
const hex = (n) => `0x${n.toString(16).toUpperCase()}`;
const jumped = (a, b) => Math.hypot(a[0] - b[0], a[2] - b[2]) > JUMP;

// frames[t][key] = { active, pos: [x, y, z] } for the 16 ring slots. A drop = a slot that becomes active, or stays active and jumps.
export function origDrops(frames) {
  const out = []; let prev = null;
  frames.forEach((row, tick) => {
    row.forEach((e, key) => {
      if (!e.active) return;
      const p = prev?.[key];
      if (!p?.active || jumped(e.pos, p.pos)) out.push({ kind: key >> 2, key, tick });
    });
    prev = row;
  });
  return out;
}

// trace rows of ours.json. Same drop rule on crate entities; key = kind*4 + (drops of that kind so far) mod 4.
export function oursDrops(trace) {
  const out = [], seq = [0, 0, 0, 0]; let prev = new Map();
  for (const row of trace) {
    const now = new Map((row.entities ?? []).filter((e) => e.kind === 'crate' && e.active).map((e) => [e.slot, e]));
    for (const [slot, e] of [...now].sort((a, b) => a[0] - b[0])) {
      const p = prev.get(slot);
      if (p && !jumped(e.pos, p.pos)) continue;
      const kind = e.sub, key = kind * 4 + (seq[kind] & 3);
      seq[kind]++;
      out.push({ kind, key, tick: row.tick });
    }
    prev = now;
  }
  return out;
}

// Adds relink: tick of the next drop into the same key (null = not overwritten).
export function withRelink(drops) {
  return drops.map((d, i) => ({ ...d, relink: drops.slice(i + 1).find((x) => x.key === d.key)?.tick ?? null }));
}

// Item 1 rows: drop n of each kind, orig vs ours. pass = both present, same key, spawn tick and relink tick.
export function compareRing(orig, ours) {
  const rows = [];
  for (let kind = 0; kind < 4; kind++) {
    const o = orig.filter((d) => d.kind === kind), u = ours.filter((d) => d.kind === kind);
    for (let i = 0; i < Math.max(o.length, u.length); i++) {
      const a = o[i] ?? null, b = u[i] ?? null;
      rows.push({ kind, n: i + 1, o: a, u: b, pass: !!a && !!b && a.key === b.key && a.tick === b.tick && a.relink === b.relink });
    }
  }
  return rows;
}

// Item 2 rows per kind that has drops: counts equal and no more than 4 (nothing after the 4th drop of the kind).
export function fourthRule(orig, ours) {
  const count = (list, kind) => list.filter((d) => d.kind === kind).length;
  return [0, 1, 2, 3].filter((k) => count(orig, k) || count(ours, k)).map((kind) => {
    const o = count(orig, kind), u = count(ours, kind);
    return { kind, o, u, pass: o === u && o <= 4 };
  });
}

const cell = (d) => (d ? `key ${d.key} (slot ${hex(RING_BASE + d.key)}) spawn ${d.tick} relink ${d.relink ?? 'none'}` : 'none');
const USAGE = 'node tools/trace/p9/rul12b.mjs [--scenario crate-ring] [--seed 1] [--orig <ticks.bin>] [--ours <ours.json>]   (--help: this text)';
const FLAGS = ['--scenario', '--seed', '--orig', '--ours'];

function readOrig(file) {
  const T = open(file), frames = [];
  try {
    for (let i = 0; i < T.n; i++) {
      const r = T.tick(i);
      frames.push(Array.from({ length: 16 }, (_, k) => { const e = T.ent(r, RING_BASE + k); return { active: e.active > 0, pos: [e.x, e.y, e.z] }; }));
    }
  } finally { T.close(); }
  return frames;
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const argv = process.argv.slice(2);
  if (argv.includes('--help')) { console.log(USAGE); process.exit(0); }
  const unknown = argv.filter((a) => a.startsWith('--') && !FLAGS.includes(a));
  if (unknown.length || argv.some((a) => FLAGS.includes(a) && argv[argv.indexOf(a) + 1] === undefined)) { console.error(USAGE); process.exit(2); }
  const arg = (f, d) => (argv.includes(f) ? argv[argv.indexOf(f) + 1] : d);
  const dir = `out/trace/lock-${arg('--scenario', 'crate-ring')}-s${arg('--seed', '1')}`;
  const origFile = arg('--orig', path.join(dir, 'ticks.bin')), oursFile = arg('--ours', path.join(dir, 'ours.json'));
  if (!fs.existsSync(origFile) || !fs.existsSync(oursFile)) {
    console.log(`missing data: ${origFile} or ${oursFile} (missing = FAIL)`);
    process.exitCode = 1;
  } else {
    const drops = withRelink(origDrops(readOrig(origFile)));
    const trace = JSON.parse(fs.readFileSync(oursFile, 'utf8')).trace ?? [];
    const ours = withRelink(oursDrops(trace));
    const rows = compareRing(drops, ours);
    console.log('item 1 crate ring slot per drop (key = kind*4 + ring; spawn and relink ticks), orig | ours');
    for (const r of rows) console.log(`  kind ${r.kind} drop ${r.n} | ${cell(r.o)} | ${cell(r.u)} | ${r.pass ? 'PASS' : 'FAIL'}`);
    const i1 = drops.length > 0 && rows.every((r) => r.pass);
    console.log(`item 1 crate ring slot per drop: ${i1 ? 'PASS' : 'FAIL'} (orig drops ${drops.length}, ours drops ${ours.length})`);
    const f = fourthRule(drops, ours);
    for (const r of f) console.log(`  kind ${r.kind}: drops orig ${r.o}, ours ${r.u} | ${r.pass ? 'PASS' : 'FAIL'}`);
    const i2 = f.length > 0 && f.every((r) => r.pass);
    console.log(`item 2 4th drop of one kind gives no new crate: ${i2 ? 'PASS' : 'FAIL'}`);
    console.log(`item 3 pickup restarts the level-end countdown on the same tick: FAIL (${ITEM3})`);
    process.exitCode = 1;   // item 3 cannot be compared yet, so the script exits 1 until it can
  }
}
