#!/usr/bin/env node
// RUL-07: P pauses with nothing drawn and nothing advancing. Ours vs original, per record.
// node tools/trace/p9/rul07.mjs --scenario <name> --seed <n> [--orig <ticks.bin>] [--ours <ours.json>] [--pause-tick 200] [--window 30]
// Dirs default to out/trace/lock-<scenario>-s<seed>/. --help prints this. Exit 0 only when all items PASS; 1 on mismatch or missing original data; 2 on usage error.
// Span: from the first record at/after the pause tick, the run of records whose tick value repeats the previous one (no tick advance).
// The original probe writes no record while paused, so its records jump over ours' span (a gap, empty span): they go from the span value to the next tick.
// Its resume window is indexed from the gap, ours from its span: the two sides are compared tick by tick, not by record index.
// (1) same span (first tick, last tick, record count) on both sides; a gap on the original matches ours' span value
// (2) inside the span (after its first record) rng and every active entity's position / state unchanged, on each side
// (3) the window of records after the span resumes: tick +1 per record, rng equal, active set / state / position (within 1.0) equal across sides
// Out of scope: shot-pixel equality (paused frames 0 px).
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { open } from './lib.mjs';
import { kindOf, ENTITY_COUNT } from '../layout.mjs';
import { stateMatches } from '../diff.mjs';

export const POS_TOL = 1.0;   // position tolerance, units (same as diff.mjs)
const COMPARABLE_KINDS = new Set(['tank', 'tank_turret', 'apc1', 'apc2', 'apc3', 'jet', 'bomber', 'cobra', 'ch53', 'c130', 'infantry', 'prize']);

// Normalized record: { tick, rng, ents: Map slot -> { x, y, z, state, raw } } for active comparable entities only.
export function origRec(T, i) {
  const r = T.tick(i), ents = new Map();
  for (let s = 0; s < ENTITY_COUNT; s++) {
    const e = T.ent(r, s);
    if (e.active === 1 && COMPARABLE_KINDS.has(kindOf(s))) ents.set(s, { x: e.x, y: e.y, z: e.z, state: T.st(r, s).state, raw: null });
  }
  return { tick: r.readUInt32LE(0), rng: r.readUInt32LE(4), ents };
}

export function oursRec(rec) {
  const ents = new Map();
  for (const e of rec.entities ?? []) if (e.active) ents.set(e.slot, { x: e.pos[0], y: e.pos[1], z: e.pos[2], state: e.state, raw: e });
  return { tick: rec.tick, rng: rec.rng >>> 0, ents };
}

// { s, e } record indices of the span, or null when no span starts at or after pauseTick.
export function spanOf(recs, pauseTick) {
  const first = recs.findIndex((r) => r.tick >= pauseTick - 1);   // ours holds the tick it had when P was pressed (P-1): the run starts there
  if (first < 0) return null;   // trace never reaches the pause tick: no span, not a repeat earlier in the run
  const i0 = Math.max(1, first);
  if (i0 >= recs.length) return null;
  let s = -1;
  for (let i = i0; i < recs.length; i++) if (recs[i].tick === recs[i - 1].tick) { s = i; break; }
  if (s < 0) return null;
  let e = s;
  while (e + 1 < recs.length && recs[e + 1].tick === recs[e].tick) e++;
  return { s, e };
}

// Original side without a span: the pause writes no record, so the records jump over ours' span value (value -> value+1).
// Empty range { s, e: s-1 } at the jump; null when the records do not jump there.
export function gapOf(recs, value) {
  const i = recs.findIndex((r) => r.tick > value);
  if (i < 1 || recs[i - 1].tick !== value) return null;
  return { s: i, e: i - 1, gap: true };
}

const sameTuple = (a, b) => a.x === b.x && a.y === b.y && a.z === b.z && a.state === b.state;
const sameEnts = (a, b) => a.size === b.size && [...a].every(([slot, v]) => b.has(slot) && sameTuple(v, b.get(slot)));

// Item 2 on one side: records (s, e] compared with their predecessor.
function zeroAdvance(recs, { s, e }) {
  let rngBad = null, entBad = null, rngN = 0, entN = 0;
  for (let i = s + 1; i <= e; i++) {
    if (recs[i].rng !== recs[i - 1].rng) { rngN++; rngBad ??= recs[i].tick; }
    if (!sameEnts(recs[i].ents, recs[i - 1].ents)) { entN++; entBad ??= recs[i].tick; }
  }
  return { rngN, entN, rngBad, entBad };
}

// Item 3 across sides: window after the span, length limited by both sides.
function resumeCheck(orig, ours, oe, ue, window) {   // oe / ue: last record of the span (or gap) on each side
  const n = Math.min(window, orig.length - 1 - oe, ours.length - 1 - ue);
  const rows = [];
  for (let j = 1; j <= n; j++) {
    const k = oe + j, m = ue + j;
    const o = orig[k], u = ours[m];
    const adv = o.tick === orig[k - 1].tick + 1 && u.tick === ours[m - 1].tick + 1;
    let why = null;
    if (!adv) why = 'tick did not advance by 1';
    else if (o.tick !== u.tick) why = `tick orig ${o.tick}, ours ${u.tick}`;
    else if (o.rng !== u.rng) why = `rng orig 0x${o.rng.toString(16)}, ours 0x${u.rng.toString(16)}`;
    else if (o.ents.size !== u.ents.size || [...o.ents.keys()].some((s) => !u.ents.has(s))) why = 'active slot set differs';
    else for (const [slot, ov] of o.ents) {
      const uv = u.ents.get(slot), kind = kindOf(slot);
      if (Math.abs(ov.x - uv.x) > POS_TOL || Math.abs(ov.y - uv.y) > POS_TOL || Math.abs(ov.z - uv.z) > POS_TOL) { why = `slot 0x${slot.toString(16)} position differs`; break; }
      if (!stateMatches(kind, ov.state, uv.raw)) { why = `slot 0x${slot.toString(16)} state orig ${ov.state}, ours ${uv.state}`; break; }
    }
    rows.push({ k, m, tick: u.tick, why });
  }
  return { rows, firstBad: rows.find((r) => r.why) ?? null, count: rows.length };
}

const range = (sp, recs) => (!sp ? 'no span' : sp.gap ? 'no records while paused (gap P-1 -> P)' : `ticks ${recs[sp.s].tick}..${recs[sp.e].tick} (${sp.e - sp.s + 1} records)`);

// Pure check. orig / ours are arrays of normalized records (origRec / oursRec). Returns items and the per-record rows.
export function check(orig, ours, { pauseTick = 200, window = 30 } = {}) {
  const su = spanOf(ours, pauseTick);
  const so = spanOf(orig, pauseTick) ?? (su ? gapOf(orig, ours[su.s].tick) : null);
  const items = [];
  const sameSpan = !!so && !!su && (so.gap || (orig[so.s].tick === ours[su.s].tick && orig[so.e].tick === ours[su.e].tick && so.e - so.s === su.e - su.s));
  items.push({ id: 1, pass: sameSpan, text: `pause span: orig ${range(so, orig)} | ours ${range(su, ours)}${sameSpan ? '' : ' | span differs or missing'}` });

  const zo = so ? zeroAdvance(orig, so) : null, zu = su ? zeroAdvance(ours, su) : null;
  const fmt = (z) => `rng changes ${z.rngN}, entity changes ${z.entN}${z.rngBad !== null ? ` (first rng tick ${z.rngBad})` : ''}${z.entBad !== null ? ` (first entity tick ${z.entBad})` : ''}`;
  const pass2 = !!zo && !!zu && zo.rngN === 0 && zo.entN === 0 && zu.rngN === 0 && zu.entN === 0;
  const bad2 = zu && (zu.rngN || zu.entN) ? zu.rngBad ?? zu.entBad : zo && (zo.rngN || zo.entN) ? zo.rngBad ?? zo.entBad : null;
  items.push({ id: 2, pass: pass2, text: `zero advance in span: orig ${zo ? fmt(zo) : 'no span'} | ours ${zu ? fmt(zu) : 'no span'}${bad2 !== null && !pass2 ? ` | FAIL at tick ${bad2}` : ''}` });

  let rs = null;
  if (so && su && so.e + 1 < orig.length && su.e + 1 < ours.length) rs = resumeCheck(orig, ours, so.e, su.e, window);
  const pass3 = !!rs && rs.count > 0 && !rs.firstBad;
  items.push({ id: 3, pass: pass3, text: !rs ? 'no records after unpause on one side' : `resume window ${rs.count} records from tick ${orig[so.e + 1].tick}: ${rs.firstBad ? `first mismatch at tick ${rs.firstBad.tick} (${rs.firstBad.why})` : 'equal'}` });

  const rows = [];
  if (so) for (let i = so.s; i <= so.e; i++) rows.push({ where: 'span', tick: orig[i].tick, o: `rng 0x${orig[i].rng.toString(16)}, ${orig[i].ents.size} ents`, u: ours[i] ? `rng 0x${ours[i].rng.toString(16)}, ${ours[i].ents.size} ents` : 'none' });
  if (rs) for (const r of rs.rows) rows.push({ where: 'resume', tick: r.tick, o: `rng 0x${orig[r.k].rng.toString(16)}`, u: `rng 0x${ours[r.m].rng.toString(16)}`, why: r.why });
  return { items, rows, pass: items.every((x) => x.pass) };
}

export function table(result) {
  const lines = ['where | tick | orig | ours | result'];
  for (const r of result.rows) lines.push(`${r.where} | ${r.tick} | ${r.o} | ${r.u} | ${r.why ? `FAIL (${r.why})` : 'PASS'}`);
  for (const it of result.items) lines.push(`(${it.id}) ${it.pass ? 'PASS' : 'FAIL'}: ${it.text}`);
  lines.push('out of scope: shot-pixel equality (paused frames differ by 0 px) is not compared here');
  return lines.join('\n');
}

export function loadOrig(file) {
  const T = open(file);
  try { return Array.from({ length: T.n }, (_, i) => origRec(T, i)); } finally { T.close(); }
}

export function loadOurs(file) {
  const j = JSON.parse(fs.readFileSync(file, 'utf8'));
  if (!Array.isArray(j.trace)) throw new Error(`no trace array in ${file}`);
  return j.trace.map(oursRec);
}

const USAGE = 'node tools/trace/p9/rul07.mjs --scenario <name> --seed <n> [--orig <ticks.bin>] [--ours <ours.json>] [--pause-tick 200] [--window 30]   (--help: this text)';
const arg = (argv, k) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : undefined);

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const argv = process.argv.slice(2);
  if (argv.includes('--help')) { console.log(USAGE); process.exit(0); }
  const scenario = arg(argv, '--scenario'), seed = arg(argv, '--seed');
  const given = arg(argv, '--orig') && arg(argv, '--ours');
  if (!given && (!scenario || !seed || !/^\d+$/.test(seed))) { console.error(USAGE); process.exit(2); }   // dirs come from scenario+seed unless both files are given
  const dir = scenario && seed ? path.resolve(`out/trace/lock-${scenario}-s${seed}`) : '';
  const origFile = arg(argv, '--orig') ?? path.join(dir, 'ticks.bin');
  const oursFile = arg(argv, '--ours') ?? path.join(dir, 'ours.json');
  const pauseTick = Number(arg(argv, '--pause-tick') ?? 200), window = Number(arg(argv, '--window') ?? 30);
  if (![pauseTick, window].every(Number.isInteger)) { console.error(USAGE); process.exit(2); }

  const missing = [origFile, oursFile].filter((f) => !fs.existsSync(f));
  if (missing.length) {
    for (const id of [1, 2, 3]) console.log(`(${id}) FAIL: missing data ${missing.join(', ')}`);
    process.exit(1);
  }
  const result = check(loadOrig(origFile), loadOurs(oursFile), { pauseTick, window });
  console.log(table(result));
  process.exitCode = result.pass ? 0 : 1;
}
