#!/usr/bin/env node
// RUL-12 / RUL-13 crate ring & countdown reset, original vs ours (scenarios crate-ring, rul13).
// Item 1: per drop, ring key (kind*4 + ring; original slot 0x1C6 + key), spawn tick and relink tick (tick of the next drop into the same key).
// Item 2: per kind, the drop count is equal in both and >= 5 (2x mdrop 4 = 8 drops wrapping the 4-slot ring).
// Item 3: a prize pickup restarts a running level-end countdown (< 150 and > 0) back to 150 (149 post-step) on the same tick (extra.bin g[13] vs ours trace[t].countdown).
// node tools/trace/p9/rul12b.mjs [--scenario crate-ring] [--seed 1] [--mode all|item3] [--orig <ticks.bin>] [--extra <extra.bin>] [--ours <ours.json>]
// Defaults: out/trace/lock-<scenario>-s<seed>/{ticks.bin,extra.bin,ours.json}. Exit 0 only when checked items PASS,
// 1 on mismatch or missing data, 2 on usage error. --help prints this text.
// Ours crate slots are GameEnt indexes (not 0x1C6-based), so ours ring index is the drop order per kind mod 4 (src/game/ai.c c130_drop).
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { open, openExtra } from './lib.mjs';

export const RING_BASE = 0x1c6;   // original slot of ring key 0 (layout.mjs prize range 0x1c6..0x1d5)
export const JUMP = 300;          // x/z move per tick that counts as a relink (catches C130 crossing lanes on seed 1)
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

// Item 2 rows per kind that has drops: counts equal and >= 5 (2x mdrop 4 = 8 drops wrapping the 4-slot ring).
export function fourthRule(orig, ours) {
  const count = (list, kind) => list.filter((d) => d.kind === kind).length;
  return [0, 1, 2, 3].filter((k) => count(orig, k) || count(ours, k)).map((kind) => {
    const o = count(orig, kind), u = count(ours, kind);
    return { kind, o, u, pass: o === u && o >= 5 };
  });
}

// Pickup resets of a running countdown (< 150 and > 0) back to 150 (149 post-step). Excludes next_level reload (1 -> 150).
export function countdownResets(cd) {
  const out = [];
  for (let t = 1; t < cd.length; t++) {
    const prev = cd[t - 1], cur = cd[t];
    if (prev > 0 && prev < 150 && (cur === 149 || (cur === 150 && prev > 1))) out.push({ tick: t, before: prev, after: cur });
  }
  return out;
}

export function compareItem3(origCd, oursCd) {
  if (!origCd) return { pass: false, rows: [], reason: 'missing extra.bin' };
  if (!oursCd || oursCd.some((v) => !Number.isFinite(v))) return { pass: false, rows: [], reason: 'ours.json missing countdown' };
  const o = countdownResets(origCd), u = countdownResets(oursCd);
  const rows = Array.from({ length: Math.max(o.length, u.length) }, (_, i) => {
    const a = o[i] ?? null, b = u[i] ?? null;
    return { n: i + 1, o: a, u: b, pass: !!a && !!b && a.tick === b.tick && a.before === b.before && a.after === b.after };
  });
  const lenOk = origCd.length === oursCd.length;
  const pass = lenOk && o.length > 0 && rows.every((r) => r.pass);
  const reason = !lenOk ? `length mismatch (orig ${origCd.length}, ours ${oursCd.length})` : o.length === 0 ? 'no pickup reset while 0 < countdown < 150' : '';
  return { pass, rows, reason };
}

const cell = (d) => (d ? `key ${d.key} (slot ${hex(RING_BASE + d.key)}) spawn ${d.tick} relink ${d.relink ?? 'none'}` : 'none');
const cdCell = (r) => (r ? `t${r.tick} ${r.before}->${r.after}` : 'none');
const USAGE = 'node tools/trace/p9/rul12b.mjs [--scenario crate-ring] [--seed 1] [--mode all|item3] [--orig <ticks.bin>] [--extra <extra.bin>] [--ours <ours.json>]   (--help: this text)';
const FLAGS = ['--scenario', '--seed', '--mode', '--orig', '--extra', '--ours'];

function readOrig(file) {
  const T = open(file), frames = [];
  try {
    for (let i = 0; i < T.n; i++) {
      const r = T.tick(i);
      frames.push(Array.from({ length: 16 }, (_, k) => { const e = T.ent(r, RING_BASE + k), par = e.active > 0 && e.parent >= 0 ? T.ent(r, e.parent) : null; return { active: e.active > 0, pos: par ? [par.x + e.x, par.y + e.y, par.z + e.z] : [e.x, e.y, e.z] }; }));
    }
  } finally { T.close(); }
  return frames;
}

function readCountdown(file) {
  const X = openExtra(file), out = [];
  try { for (let i = 0; i < X.n; i++) out.push(X.g(X.rec(i)).countdown); }
  finally { X.close(); }
  return out;
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const argv = process.argv.slice(2);
  if (argv.includes('--help')) { console.log(USAGE); process.exit(0); }
  const unknown = argv.filter((a) => a.startsWith('--') && !FLAGS.includes(a));
  if (unknown.length || argv.some((a) => FLAGS.includes(a) && argv[argv.indexOf(a) + 1] === undefined)) { console.error(USAGE); process.exit(2); }
  const arg = (f, d) => (argv.includes(f) ? argv[argv.indexOf(f) + 1] : d);
  const mode = arg('--mode', 'all');
  if (mode !== 'all' && mode !== 'item3') { console.error(USAGE); process.exit(2); }
  const dir = `out/trace/lock-${arg('--scenario', 'crate-ring')}-s${arg('--seed', '1')}`;
  const origFile = arg('--orig', path.join(dir, 'ticks.bin'));
  const extraFile = arg('--extra', arg('--orig', null) ? path.join(path.dirname(origFile), 'extra.bin') : path.join(dir, 'extra.bin'));
  const oursFile = arg('--ours', path.join(dir, 'ours.json'));
  if ((mode === 'all' && !fs.existsSync(origFile)) || !fs.existsSync(oursFile)) {
    console.log(`missing data: ${mode === 'all' && !fs.existsSync(origFile) ? origFile : oursFile} (missing = FAIL)`);
    process.exitCode = 1;
  } else {
    const trace = JSON.parse(fs.readFileSync(oursFile, 'utf8')).trace ?? [];
    let ok = true;
    if (mode === 'all') {
      const drops = withRelink(origDrops(readOrig(origFile)));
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
      ok = i1 && i2;
    }
    const origCd = fs.existsSync(extraFile) ? readCountdown(extraFile) : null;
    const oursCd = trace.map((r) => r.countdown);
    const i3 = compareItem3(origCd, oursCd);
    for (const r of i3.rows) console.log(`  reset ${r.n} | orig ${cdCell(r.o)} | ours ${cdCell(r.u)} | ${r.pass ? 'PASS' : 'FAIL'}`);
    console.log(`item 3 pickup restarts the level-end countdown on the same tick: ${i3.pass ? 'PASS' : 'FAIL'}${i3.reason ? ` (${i3.reason})` : ''}`);
    process.exitCode = ok && i3.pass ? 0 : 1;
  }
}
