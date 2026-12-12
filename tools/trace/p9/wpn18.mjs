#!/usr/bin/env node
// WPN-18 / WPN-19: weapon cycling, default ammo at tick 1, pickups and caps. Ours vs original.
// node tools/trace/p9/wpn18.mjs --scenario <wpn-cycle|wpn-noammo|wpn-cap> [--seed 1] [--orig <extra.bin>] [--ours <ours.json>]
// Items: (1) the original weapon is derived from the ammo counter that drops on a shot (gun bullets, cannon shells, pistol clip); it must equal ours player.weapon on that tick.
// (2) bullets/shells/missiles/flares/clip at tick 1 equal. (3) on every tick a counter rises (pickup) the value after equals ours; no counter above 500/20/20/20 on either side.
// (4) extra.bin byte 36 (0x4478F0 weapon_mode) equals ours player.weapon on every tick (covers Space presses without a shot & empty-weapon skips).
// Exit 0 only when all four PASS; 1 on mismatch or missing data; 2 on usage error. --help prints this.
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { openExtra } from './lib.mjs';

export const CAPS = { bullets: 500, shells: 20, missiles: 20, flares: 20 };   // level Ammo caps (level.c amax); pistol clip is not capped here
const ORIG_OFF = { bullets: 8, shells: 12, missiles: 16, flares: 20, clip: 24 };   // extra.bin record bytes (probe.c g[14], DWORD 2..6); byte 36 (DWORD 9) = 0x4478F0 weapon_mode
const KEYS = Object.keys(ORIG_OFF);
const WEAPON_KEYS = ['bullets', 'shells', 'clip'];   // weapon index 0 gun, 1 cannon, 2 pistol (game.c cur_ammo)

// Original: per tick the five counters plus weapon_mode (byte 36).
export function origRows(X) {
  const out = [];
  for (let t = 0; t < X.n; t++) {
    const r = X.rec(t);
    out.push({ ...Object.fromEntries(KEYS.map((k) => [k, r.readInt32LE(ORIG_OFF[k])])), weapon: r.readInt32LE(36) });
  }
  return out;
}

// Ours: per trace index the five counters plus weapon ({} when the run has no player block).
export function oursRows(j) {
  return j.trace.map((row) => (row.player
    ? { ...Object.fromEntries(KEYS.map((k) => [k, row.player[k]])), weapon: row.player.weapon }
    : {}));
}

// WPN-18 (1): the weapon that fired on tick t is the one whose counter dropped. Ticks with no drop give no row.
export function cycleRows(orig, ours) {
  const rows = [];
  for (let t = 1; t < orig.length; t++) {
    const dropped = WEAPON_KEYS.map((k, w) => [k, w]).filter(([k]) => orig[t][k] < orig[t - 1][k]);
    if (dropped.length === 0) continue;
    const o = dropped.length === 1 ? dropped[0][1] : `ambiguous(${dropped.map(([k]) => k).join('+')})`;
    const u = ours[t]?.weapon;
    rows.push({ tick: t, field: 'weapon', o, u, pass: dropped.length === 1 && o === u });
  }
  return rows;
}

// WPN-19 (2): the five counters at tick 1.
export function defaultRows(orig, ours) {
  return KEYS.map((k) => ({ tick: 1, field: k, o: orig[1]?.[k], u: ours[1]?.[k], pass: orig[1] !== undefined && orig[1][k] === ours[1]?.[k] }));
}

// WPN-19 (3): pickup = a counter rises. Pass = value after the pickup equals ours and is within cap. Cap rows fail any tick above cap on either side.
export function pickupRows(orig, ours) {
  const rows = [];
  for (let t = 1; t < orig.length; t++) for (const k of Object.keys(CAPS)) {
    if (orig[t][k] <= orig[t - 1][k]) continue;
    const u = ours[t]?.[k];
    rows.push({ kind: 'pickup', tick: t, field: k, o: orig[t][k], u, pass: orig[t][k] === u && u <= CAPS[k] });
  }
  for (let t = 0; t < orig.length; t++) for (const k of Object.keys(CAPS)) {
    const u = ours[t]?.[k];
    if (orig[t][k] > CAPS[k] || (u ?? Infinity) > CAPS[k]) rows.push({ kind: 'cap', tick: t, field: k, o: orig[t][k], u, pass: false, note: `above cap ${CAPS[k]}` });
  }
  return rows;
}

// WPN-18 (4): extra.bin byte 36 (0x4478F0 weapon_mode) vs ours player.weapon on every tick.
export function modeRows(orig, ours) {
  const rows = [];
  for (let t = 0; t < orig.length; t++) {
    const o = orig[t].weapon, u = ours[t]?.weapon;
    if (o !== u) rows.push({ tick: t, field: 'weapon_mode', o, u, pass: false });
  }
  return rows;
}

// One result per quoted item. Lengths differing (missing ticks on one side) fails every item.
export function compareAll(orig, ours) {
  const lenOk = orig.length > 0 && ours.length === orig.length;
  const c = cycleRows(orig, ours), d = defaultRows(orig, ours), p = pickupRows(orig, ours), m = modeRows(orig, ours);
  const pickups = p.filter((r) => r.kind === 'pickup');
  return [
    { id: 'WPN-18 (1) weapon cycling', rows: c, pass: lenOk && c.length > 0 && c.every((r) => r.pass), reason: c.length ? '' : 'no shot in the original, nothing to derive' },
    { id: 'WPN-19 (2) default ammo at tick 1', rows: d, pass: lenOk && d.every((r) => r.pass), reason: '' },
    { id: 'WPN-19 (3) pickup over cap', rows: p, pass: lenOk && pickups.length > 0 && p.every((r) => r.pass), reason: pickups.length ? '' : 'no pickup in the original' },
    { id: 'WPN-18 (4) weapon_mode per tick', rows: m, pass: lenOk && m.length === 0, reason: lenOk ? (m.length ? '' : `${orig.length}/${orig.length} ticks match`) : 'length mismatch' },
  ];
}

export function table(rows) {
  return ['tick | field | orig | ours | result', ...rows.map((r) => `${r.tick} | ${r.field} | ${r.o} | ${r.u} | ${r.pass ? 'PASS' : 'FAIL'}${r.note ? ` (${r.note})` : ''}`)].join('\n');
}

const USAGE = 'node tools/trace/p9/wpn18.mjs --scenario <wpn-cycle|wpn-noammo|wpn-cap> [--seed <n>] [--orig <extra.bin>] [--ours <ours.json>]   (--help: this text)';

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const argv = process.argv.slice(2);
  const arg = (name) => (argv.includes(name) ? argv[argv.indexOf(name) + 1] : undefined);
  if (argv.includes('--help')) { console.log(USAGE); process.exit(0); }
  const scen = arg('--scenario'), seed = arg('--seed') ?? '1';
  const dir = scen ? path.join('out/trace', `lock-${scen}-s${seed}`) : null;
  const oursFile = arg('--ours') ?? (dir ? path.join(dir, 'ours.json') : null);
  const origFile = arg('--orig') ?? (dir ? path.join(dir, 'extra.bin') : null);
  if (!oursFile || !origFile) { console.error(USAGE); process.exit(2); }

  if (!fs.existsSync(origFile)) {
    console.log(`original extra.bin not recorded (${origFile}): every item FAILs`);
    process.exitCode = 1;
  } else {
    const ours = fs.existsSync(oursFile) ? oursRows(JSON.parse(fs.readFileSync(oursFile, 'utf8'))) : [];
    const X = openExtra(origFile);
    let orig;
    try { orig = origRows(X); } finally { X.close(); }
    const items = compareAll(orig, ours);
    for (const it of items) {
      console.log(`\n${it.id}`);
      if (it.rows.length) console.log(table(it.rows));
      if (it.reason) console.log(`reason: ${it.reason}`);
      console.log(`${it.id}: ${it.pass ? 'PASS' : 'FAIL'}`);
    }
    console.log('\n  Pistol clip has no cap in this check (spec object-weapons: clamp 0x24 on pickup).');
    process.exitCode = items.every((it) => it.pass) ? 0 : 1;
  }
}
