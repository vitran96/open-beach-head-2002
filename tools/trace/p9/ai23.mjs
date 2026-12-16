#!/usr/bin/env node
// AI-23: shot-down cobra / CH53 fall, ours vs original. Items:
//   1. the shot unit's state sequence 2 -> dead start -> dead fall (orig numbering) with the tick of each transition equal in orig and ours
//   2. the fall tail (from the orig fall start to the orig inactive tick): position per tick within TOL, and the inactive tick equal
//   3. ch53-down only: a kill in flight is recorded, tick of kill equal (cobra-down: not evaluated here)
// node tools/trace/p9/ai23.mjs --scenario <cobra-down|ch53-down> [--seed n] [--orig <ticks.bin>] [--ours <ours.json>]
// Defaults: out/trace/lock-<scenario>-s<seed>/ticks.bin and ours.json. Exit 0 only when every evaluated item PASSes;
// 1 on any mismatch or missing data (missing = FAIL); 2 on usage error. --help prints this text.
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { parseTrace, decodeSlot } from '../decode.mjs';
import { slotsOfKind } from '../layout.mjs';
import { mapState, worldPos } from '../diff.mjs';

export const TOL = 1;   // position tolerance, units (as POS_TOL in diff.mjs)
const KINDS = { 'cobra-down': 'cobra', 'ch53-down': 'ch53' };
const ACTIVE = 1, OURS_DEAD = 99, FLIGHT_START = 2;
const USAGE = 'node tools/trace/p9/ai23.mjs --scenario <cobra-down|ch53-down> [--seed n] [--orig <ticks.bin>] [--ours <ours.json>]   (--help: this text)';

// Orig: runs of one slot while active, [{ state, tick }] (first tick of each state run), and the first tick after activity ends (-1 = still active).
export function origUnit(buf, slot) {
  const { tickCount } = parseTrace(buf);
  const runs = [];
  let inactive = -1, seen = false;
  for (let t = 0; t < tickCount; t++) {
    const d = decodeSlot(buf, t, slot);
    if (d.entity.active === ACTIVE) {
      seen = true;
      const st = d.state.state;
      if (!runs.length || runs[runs.length - 1].state !== st) runs.push({ state: st, tick: t });
    } else if (seen && inactive < 0) inactive = t;
  }
  return { runs, inactive };
}

// The shot unit: first slot of the kind whose runs hold a dead-start state directly followed by the dead-fall state (orig numbers from mapState).
export function findShot(buf, kind) {
  const [start, fall] = mapState(kind, OURS_DEAD).orig ?? [];
  if (start === undefined) return null;
  for (const slot of slotsOfKind(kind)) {
    const u = origUnit(buf, slot);
    const i = u.runs.findIndex((r, k) => r.state === start && u.runs[k + 1]?.state === fall);
    if (i >= 0) return { slot, ...u, i };
  }
  return null;
}

// Ours: runs of the kind's entity in one slot (index = tick). Absent or active false = inactive. ents[t] = the entity at tick t or null.
export function oursUnit(ours, kind, slot) {
  const ents = ours.trace.map((r) => (r.entities ?? []).find((x) => x.slot === slot && x.kind === kind && x.active !== false && x.active !== 0) ?? null);
  const runs = [];
  let inactive = -1, seen = false;
  ents.forEach((e, t) => {
    if (e) {
      seen = true;
      if (!runs.length || runs[runs.length - 1].state !== e.state) runs.push({ state: e.state, tick: t });
    } else if (seen && inactive < 0) inactive = t;
  });
  return { runs, inactive, ents };
}

const fmt = (p) => (p ? p.map((c) => c.toFixed(2)).join(' ') : 'none');

// Returns [{ id, pass, text }] for the items this comparer evaluates for the kind.
export function compareShot(origBuf, ours, kind) {
  const items = [];
  const shot = findShot(origBuf, kind);
  if (!shot) {
    const why = 'no shot-down unit in the original (no slot with the dead start directly followed by the dead fall)';
    items.push({ id: 1, pass: false, text: why }, { id: 2, pass: false, text: why });
    if (kind === 'ch53') items.push({ id: 3, pass: false, text: why });
    return items;
  }
  const { runs, i, slot, inactive } = shot;
  const [, fall] = mapState(kind, OURS_DEAD).orig;
  const start = runs[i].tick, fallTick = runs[i + 1].tick;
  const u = oursUnit(ours, kind, slot);
  const o2 = u.runs.find((r) => r.state === FLIGHT_START) ?? null;
  const oKill = u.runs.find((r) => r.state === OURS_DEAD) ?? null;

  // item 1: state 2 -> dead start -> dead fall
  const bad1 = [];
  const t2 = runs[i - 1]?.state === FLIGHT_START ? runs[i - 1].tick : null;
  if (t2 === null) bad1.push(`orig state before the dead start is ${runs[i - 1]?.state}, not ${FLIGHT_START}`);
  if (t2 !== null && o2?.tick !== t2) bad1.push(`state ${FLIGHT_START} orig t=${t2}, ours t=${o2?.tick ?? 'none'}`);
  if (!oKill) bad1.push('ours never enters state 99');
  else {
    if (!(mapState(kind, OURS_DEAD).orig).includes(runs[i].state)) bad1.push(`ours state 99 does not map to orig ${runs[i].state}`);
    if (oKill.tick !== start) bad1.push(`dead start orig t=${start}, ours t=${oKill.tick}`);
  }
  const oFallTick = u.ents.findIndex((e, t) => t >= (oKill?.tick ?? Infinity) && e?.state === OURS_DEAD && e?.crash_init === 0);
  if (oFallTick < 0) bad1.push(`dead fall (orig ${fall}) orig t=${fallTick}, ours crash_init === 0 missing`);
  else if (oFallTick !== fallTick) bad1.push(`dead fall (orig ${fall}) orig t=${fallTick}, ours t=${oFallTick}`);
  items.push({ id: 1, pass: bad1.length === 0, text: `${bad1.join('; ') || `2 t=${t2}, dead start t=${start}, fall t=${fallTick}`}` });

  // item 2: fall tail from the orig fall start to the inactive tick
  const bad2 = [];
  const n = parseTrace(origBuf).tickCount;
  const tEnd = inactive >= 0 ? inactive : n;
  if (inactive < 0) bad2.push('orig unit still active at the end of the run');
  let tailTicks = 0;
  for (let t = fallTick; t < tEnd && bad2.length < 3; t++, tailTicks++) {
    const w = worldPos(origBuf, t, decodeSlot(origBuf, t, slot));
    const e = u.ents[t] ?? null;
    if (!w) bad2.push(`tick ${t}: orig frame unresolved`);
    else if (!e) bad2.push(`tick ${t}: ours inactive, orig active`);
    else if (w.pos.some((c, k) => Math.abs(c - e.pos[k]) > TOL)) bad2.push(`tick ${t} pos orig (${fmt(w.pos)}), ours (${fmt(e.pos)})`);
  }
  if (u.inactive !== inactive) bad2.push(`inactive tick orig ${inactive}, ours ${u.inactive}`);
  items.push({ id: 2, pass: bad2.length === 0, text: bad2.length ? bad2.join('; ') : `${tailTicks} tail ticks t=${fallTick}..${tEnd - 1} within ${TOL}, inactive t=${inactive} both` });

  // item 3: ch53 kill in flight (the state before the kill is a flight state, 2..12) and the kill tick equal
  if (kind === 'ch53') {
    const pre = runs[i - 1]?.state;
    const flight = pre >= 2 && pre <= 12;
    const pass = flight && !!oKill && oKill.tick === start;
    items.push({ id: 3, pass, text: `orig kill t=${start} after state ${pre} (${flight ? 'in flight' : 'not in flight'}), ours kill record (state 99) t=${oKill?.tick ?? 'none'}` });
  }
  return items;
}

function main(argv) {
  if (argv.includes('--help')) { console.log(USAGE); return 0; }
  const arg = (k) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : undefined);
  const scenario = arg('--scenario'), kind = KINDS[scenario];
  if (!kind) { console.error(USAGE); return 2; }
  const seed = Number(arg('--seed') ?? 1);
  if (!Number.isInteger(seed)) { console.error(USAGE); return 2; }
  const dir = path.resolve(`out/trace/lock-${scenario}-s${seed}`);
  const origFile = path.resolve(arg('--orig') ?? path.join(dir, 'ticks.bin'));
  const oursFile = path.resolve(arg('--ours') ?? path.join(dir, 'ours.json'));
  const evaluated = kind === 'ch53' ? [1, 2, 3] : [1, 2];
  let items;
  if (!fs.existsSync(origFile) || !fs.existsSync(oursFile)) {
    const why = `missing data: ${!fs.existsSync(origFile) ? origFile : ''} ${!fs.existsSync(oursFile) ? oursFile : ''}`.trim();
    items = evaluated.map((id) => ({ id, pass: false, text: why }));
  } else {
    items = compareShot(fs.readFileSync(origFile), JSON.parse(fs.readFileSync(oursFile, 'utf8')), kind);
  }
  for (const it of items) console.log(`AI-23 item ${it.id} ${it.pass ? 'PASS' : 'FAIL'}: ${it.text}`);
  if (kind !== 'ch53') console.log('AI-23 item 3 n/a: cobra-down (the kill-in-flight item is ch53-down only)');
  return items.every((it) => it.pass) && items.length === evaluated.length ? 0 : 1;
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) process.exitCode = main(process.argv.slice(2));
