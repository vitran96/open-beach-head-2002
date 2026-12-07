#!/usr/bin/env node
// WPN-10 / WPN-11 / WPN-20 (cannon, held fire): shell spawn ticks, shell ground impact, barrel recoil. Ours vs original.
// node tools/trace/p9/wpn10.mjs --scenario wpn-cannon [--seed 1] [--orig <lock dir>] [--ours <ours.json>]
//   Defaults: out/trace/lock-<scenario>-s<seed>/ (ticks.bin, extra.bin) and its ours.json. Exit 0 when all three items PASS,
//   1 on any FAIL (missing original data is a FAIL), 2 on usage error. --help prints this text.
// Shells: the gun-shell pool 0x476E00 (6 rows, extra.bin) is shared with tank shells and has no owner field, so original
// player shells are the rows born within PLAYER_XZ of the player origin (same rule as ai19.mjs). Ours: entity kind pshell.
// Impact = last active tick of a shell row (a unit hit ends a row too; the pool cannot tell them apart).
// Barrel: original = ticks.bin entity 24 pos_z (0x44B8A4) minus its tick-0 value. Ours has no barrel field: cannot compare.
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { open as openTicks, openExtra } from './lib.mjs';

export const SPAWN_GAP = 30;      // cannon cooldown: game.c cannon_cd = 30 after a shot
export const IMPACT_TICKS = 1;    // item 3 tolerance, ticks
export const IMPACT_UNITS = 1;    // item 3 tolerance, units
export const BARREL_TOL = 0.01;   // item 2 float tolerance, units
export const BARREL_SLOT = 24;    // cannon model entity
export const PLAYER_XZ = 700;     // a shell born this close (xz) to the player origin is a player shell
const SHELL_OFF = 56 + 80 * 40;   // extra.bin record: 56 B globals, then the 80-row bullet pool, then the 6-row shell pool
const SHELL_ROWS = 6;

const dist = (a, b) => Math.hypot(...a.map((c, k) => c - b[k]));
const fmt = (p) => p.map((c) => c.toFixed(3)).join(' ');
const gaps = (ts) => ts.slice(1).map((t, i) => t - ts[i]);

// frames: [{ tick, items: [{ slot, pos }] }] -> one run per slot: birth tick, last active tick (end), bpos (pos at birth), pos (pos at end).
export function runs(frames) {
  const live = new Map(), out = [];
  for (const { tick, items } of frames) {
    const now = new Set();
    for (const it of items) {
      now.add(it.slot);
      const g = live.get(it.slot) ?? { slot: it.slot, birth: tick, bpos: it.pos };
      g.end = tick; g.pos = it.pos; live.set(it.slot, g);
    }
    for (const [slot, g] of live) if (!now.has(slot)) { out.push(g); live.delete(slot); }
  }
  out.push(...live.values());
  return out.sort((a, b) => a.birth - b.birth || a.slot - b.slot);
}

export function oursShells(j) {
  return runs(j.trace.map((row) => ({ tick: row.tick, items: (row.entities ?? []).filter((e) => e.kind === 'pshell' && e.active).map((e) => ({ slot: e.slot, pos: e.pos })) })));
}

// X = openExtra(extra.bin). Player shells only (see header).
export function origShells(X) {
  const frames = [];
  for (let t = 0; t < X.n; t++) {
    const r = X.rec(t), items = [];
    for (let s = 0; s < SHELL_ROWS; s++) {
      const o = SHELL_OFF + s * 40;
      if (r.readInt32LE(o) === 1) items.push({ slot: s, pos: [0x0C, 0x10, 0x14].map((d) => r.readFloatLE(o + d)) });
    }
    frames.push({ tick: t, items });
  }
  return runs(frames).filter((g) => Math.hypot(g.bpos[0], g.bpos[2]) < PLAYER_XZ);
}

// z of the values relative to tick 0 (the rest position); null when any tick has no value.
export const relative = (zs) => (zs.some((z) => z === null) ? null : zs.map((z) => z - zs[0]));

// T = open(ticks.bin)
export function origBarrel(T) {
  const zs = [];
  for (let t = 0; t < T.n; t++) zs.push(T.ent(T.tick(t), BARREL_SLOT).z);
  return relative(zs);
}

// Ours records no barrel field (see the cannot-compare note); an entity with this slot is read if one is ever dumped.
export function oursBarrel(j) {
  return relative(j.trace.map((row) => { const e = (row.entities ?? []).find((x) => x.slot === BARREL_SLOT && x.kind); return e ? e.pos[2] : null; }));
}

const cell = (x) => (x === undefined || x === null ? 'none' : x);
const shellCell = (g) => (g ? `end t${g.end} [${fmt(g.pos)}]` : 'none');

// orig/ours: { shells, barrel } as above; orig.shells / orig.barrel null = not recorded. Returns { items, rows }.
export function evaluate(orig, ours) {
  const items = [], rows = [];
  // (1) WPN-10: spawn ticks, equal tick by tick, 30 apart
  {
    const ot = orig.shells ? orig.shells.map((g) => g.birth) : null, ut = ours.shells.map((g) => g.birth);
    const r = [];
    for (let i = 0; i < Math.max(ot?.length ?? 0, ut.length); i++) r.push({ item: '(1) WPN-10', label: `spawn #${i + 1}`, o: cell(ot?.[i]), u: cell(ut[i]), pass: ot !== null && ot[i] !== undefined && ot[i] === ut[i] });
    let detail;
    if (ot === null) detail = 'original shells not recorded (extra.bin missing)';
    else if (ot.length < 2) detail = `original has ${ot.length} player spawn(s), need 2 to see a gap`;
    else if (r.some((x) => !x.pass)) { const b = r.find((x) => !x.pass); detail = `${b.label}: orig t${b.o}, ours t${b.u}`; }
    else if (gaps(ot).some((g) => g !== SPAWN_GAP)) { const k = gaps(ot).findIndex((g) => g !== SPAWN_GAP); detail = `orig gap ${gaps(ot)[k]} between spawn #${k + 1} and #${k + 2}`; }
    else detail = `spawns at ${ot.map((t) => `t${t}`).join(', ')}, all ${SPAWN_GAP} apart`;
    const pass = detail.startsWith('spawns at');
    items.push({ id: '(1) WPN-10', label: 'shell spawn ticks 30 apart, orig = ours', pass, detail });
    rows.push(...r);
  }
  // (2) WPN-20: barrel offset per tick, equal per tick
  {
    const oz = orig.barrel, uz = ours.barrel, r = [];
    let detail;
    if (!oz) detail = 'original ticks.bin not recorded';
    else if (!uz) detail = 'cannot compare: ours records no barrel offset (see note)';
    else if (oz.length !== uz.length) detail = `tick count orig ${oz.length}, ours ${uz.length}`;
    else {
      for (let t = 0; t < oz.length; t++) if (Math.abs(oz[t]) > BARREL_TOL || Math.abs(uz[t]) > BARREL_TOL)
        r.push({ item: '(2) WPN-20', label: `tick ${t}`, o: oz[t].toFixed(2), u: uz[t].toFixed(2), pass: Math.abs(oz[t] - uz[t]) <= BARREL_TOL });
      const bad = r.find((x) => !x.pass);
      if (bad) detail = `first mismatch at ${bad.label}: orig ${bad.o}, ours ${bad.u}`;
      else if (!oz.some((v) => Math.abs(v) > BARREL_TOL)) detail = 'original shows no recoil';
      else detail = `${oz.length} ticks equal; recoil on ${r.length} ticks`;
    }
    items.push({ id: '(2) WPN-20', label: 'barrel recoil offset per tick, orig = ours', pass: !!oz && !!uz && oz.length === uz.length && r.length > 0 && r.every((x) => x.pass) && oz.some((v) => Math.abs(v) > BARREL_TOL), detail });
    rows.push(...r);
  }
  // (3) WPN-11: shell ground impact (last active tick and position), within 1 tick / 1 unit, paired by birth tick and index
  {
    const r = [];
    if (!orig.shells) items.push({ id: '(3) WPN-11', label: 'shell ground impact tick and position, orig = ours', pass: false, detail: 'original shells not recorded (extra.bin missing)' });
    else {
      const os = orig.shells, matched = new Set(), seen = new Map();
      for (const u of ours.shells) {
        const k = seen.get(u.birth) ?? 0; seen.set(u.birth, k + 1);
        const o = os.filter((x) => x.birth === u.birth)[k] ?? null;
        if (o) matched.add(o);
        r.push({ item: '(3) WPN-11', label: `shell born t${u.birth}`, o: shellCell(o), u: shellCell(u), pass: !!o && Math.abs(o.end - u.end) <= IMPACT_TICKS && dist(o.pos, u.pos) <= IMPACT_UNITS, _o: o, _u: u });
      }
      for (const o of os) if (!matched.has(o)) r.push({ item: '(3) WPN-11', label: `shell born t${o.birth}`, o: shellCell(o), u: 'none', pass: false, _o: o, _u: null });
      const bad = r.find((x) => !x.pass);
      const detail = !r.length ? 'no player shells in either trace'
        : bad ? `${bad.label}: impact orig t${bad._o?.end ?? 'none'} vs ours t${bad._u?.end ?? 'none'}${bad._o && bad._u ? `, dist ${dist(bad._o.pos, bad._u.pos).toFixed(3)}` : ''}`
        : `${r.length} shell(s) within ${IMPACT_TICKS} tick and ${IMPACT_UNITS} unit`;
      items.push({ id: '(3) WPN-11', label: 'shell ground impact tick and position, orig = ours', pass: r.length > 0 && !bad, detail });
      rows.push(...r.map(({ _o, _u, ...x }) => x));
    }
  }
  return { items, rows };
}

const USAGE = 'node tools/trace/p9/wpn10.mjs --scenario <name> [--seed <n>] [--orig <lock dir>] [--ours <ours.json>]   (--help: this text)';

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const argv = process.argv.slice(2);
  if (argv.includes('--help')) { console.log(USAGE); process.exit(0); }
  const arg = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
  const scen = arg('--scenario', null), seed = arg('--seed', '1');
  const scenDir = scen ? `out/trace/lock-${scen}-s${seed}` : null;
  const origDir = arg('--orig', scenDir), oursFile = arg('--ours', scenDir && path.join(scenDir, 'ours.json'));
  if (!origDir || !oursFile) { console.error(USAGE); process.exit(2); }
  if (!fs.existsSync(oursFile)) { console.log(`ours.json not found: ${oursFile}`); process.exitCode = 1; }
  else {
    const j = JSON.parse(fs.readFileSync(oursFile, 'utf8'));
    const orig = { shells: null, barrel: null };
    const xf = path.join(origDir, 'extra.bin'), tf = path.join(origDir, 'ticks.bin');
    if (fs.existsSync(xf)) { const X = openExtra(xf); try { orig.shells = origShells(X); } finally { X.close(); } }
    if (fs.existsSync(tf)) { const T = openTicks(tf); try { orig.barrel = origBarrel(T); } finally { T.close(); } }
    const { items, rows } = evaluate(orig, { shells: oursShells(j), barrel: oursBarrel(j) });
    console.log('item | label | orig | ours | result');
    for (const r of rows) console.log(`${r.item} | ${r.label} | ${r.o} | ${r.u} | ${r.pass ? 'PASS' : 'FAIL'}`);
    console.log('');
    for (const it of items) console.log(`${it.pass ? 'PASS' : 'FAIL'} ${it.id} ${it.label}: ${it.detail}`);
    if (!oursBarrel(j)) console.log('cannot compare (2): ours.json has no cannon barrel field; the offset exists only as game_cannon_recoil() (src/game/game.c) applied as a translate in src/engine/gfx.c. Original side read from ticks.bin entity 24 pos_z.');
    process.exitCode = items.every((it) => it.pass) ? 0 : 1;
  }
}
