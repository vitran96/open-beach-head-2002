#!/usr/bin/env node
// WPN-16: missile, bomb, cobra rocket and APC3 rocket impact tick & position, orig vs ours.
// node tools/trace/p9/wpn16.mjs --scenario <wpn-missile|wpn-missile-sold|bomber|cobra|apc3> [--seed <n>] [--orig <run dir|ticks.bin>] [--ours <ours.json>]
//   Defaults: out/trace/lock-<scenario>-s<seed>/ticks.bin and ours.json. Exit 0 on PASS, 1 on FAIL or missing data, 2 on usage error. --help prints this text.
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { open as openTicks } from './lib.mjs';

export const IMPACT_TICKS = 1;
export const IMPACT_UNITS = 1;
export const JUMP_DIST = 500; // max projectile speed is 280/tick; a larger jump in one slot is consecutive-tick reuse

const range = (lo, hi) => Array.from({ length: hi - lo + 1 }, (_, i) => lo + i);
export const KINDS = {
  missile: { slots: [0x1d6, 0x1d7], oursKind: 'missile' },
  bomb: { slots: range(0x1f0, 0x207), oursKind: 'bomb' },
  cobra: { slots: range(0x1e0, 0x1eb), oursKind: 'erocket', sub: 0 },
  apc3: { slots: range(0x1d8, 0x1df), oursKind: 'erocket', sub: 1 },
};
export const SCENARIOS = {
  'wpn-missile': 'missile',
  'wpn-missile-sold': 'missile',
  'wpn-missile-jet': 'missile',
  bomber: 'bomb',
  cobra: 'cobra',
  apc3: 'apc3',
};

const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
const fmt = (p) => p.map((c) => c.toFixed(3)).join(' ');
const cell = (g) => (g ? `t${g.birth}..t${g.end} [${fmt(g.pos)}]` : 'none');

// frames: [{ tick, items: [{ slot, pos }] }] -> one run per flight: slot, birth, end (last active tick), pos (pos at end).
export function runs(frames) {
  const live = new Map(), out = [];
  for (const { tick, items } of frames) {
    const now = new Set();
    for (const it of items) {
      now.add(it.slot);
      let g = live.get(it.slot);
      if (g && dist(g.pos, it.pos) > JUMP_DIST) { out.push(g); g = null; }
      if (!g) g = { slot: it.slot, birth: tick };
      g.end = tick; g.pos = it.pos;
      live.set(it.slot, g);
    }
    for (const [slot, g] of live) if (!now.has(slot)) { out.push(g); live.delete(slot); }
  }
  out.push(...live.values());
  return out.sort((a, b) => a.birth - b.birth || a.slot - b.slot);
}

// T = open(ticks.bin). Unfired APC3 pod rockets sit parented (parent >= 0) until launch, so only parent < 0 is in flight.
export function origProjectiles(T, kind) {
  const { slots } = KINDS[kind], frames = [];
  for (let t = 0; t < T.n; t++) {
    const r = T.tick(t), items = [];
    for (const slot of slots) {
      const e = T.ent(r, slot);
      if (e.active > 0 && e.parent < 0) items.push({ slot, pos: [e.x, e.y, e.z] });
    }
    frames.push({ tick: t, items });
  }
  return runs(frames);
}

// j = parsed ours.json; returns null when j has no trace array.
export function oursProjectiles(j, kind) {
  if (!Array.isArray(j?.trace)) return null;
  const { oursKind, sub } = KINDS[kind];
  return runs(j.trace.map((row) => ({
    tick: row.tick,
    items: (row.entities ?? [])
      .filter((e) => e.kind === oursKind && e.active && (sub === undefined || e.sub === undefined || e.sub === sub))
      .map((e) => ({ slot: e.slot, pos: e.pos })),
  })));
}

// Pair flights by birth tick and index within that birth tick; pass = within IMPACT_TICKS and IMPACT_UNITS.
export function evaluate(orig, ours, kind = 'projectile') {
  if (!orig) return { pass: false, detail: 'original ticks.bin missing', rows: [] };
  if (!ours) return { pass: false, detail: 'ours.json missing or has no trace array', rows: [] };
  const byBirth = new Map();
  for (const o of orig) byBirth.set(o.birth, [...(byBirth.get(o.birth) ?? []), o]);
  const seen = new Map(), rows = [];
  for (const u of ours) {
    const k = seen.get(u.birth) ?? 0; seen.set(u.birth, k + 1);
    const o = byBirth.get(u.birth)?.[k] ?? null;
    const d = o ? dist(o.pos, u.pos) : null;
    const dt = o ? Math.abs(o.end - u.end) : null;
    rows.push({
      label: `#${rows.length + 1} born t${u.birth}`,
      o: cell(o), u: cell(u),
      pass: !!o && dt <= IMPACT_TICKS && d <= IMPACT_UNITS,
      _o: o, _u: u, _d: d,
    });
  }
  for (const [b, list] of byBirth) {
    for (let k = seen.get(b) ?? 0; k < list.length; k++) {
      const o = list[k];
      rows.push({ label: `#${rows.length + 1} born t${o.birth}`, o: cell(o), u: 'none', pass: false, _o: o, _u: null, _d: null });
    }
  }
  const bad = rows.find((r) => !r.pass);
  const detail = !rows.length ? `no ${kind} projectiles in either trace`
    : bad ? `${bad.label}: orig t${bad._o?.end ?? 'none'} vs ours t${bad._u?.end ?? 'none'}${bad._d !== null ? `, dist ${bad._d.toFixed(3)}` : ''}`
    : `${rows.length}/${rows.length} ${kind}(s) within ${IMPACT_TICKS} tick and ${IMPACT_UNITS} unit`;
  return { pass: rows.length > 0 && !bad, detail, rows: rows.map(({ _o, _u, _d, ...r }) => r) };
}

function inferScenario(origArg) {
  if (!origArg) return null;
  const base = path.basename(origArg.endsWith('.bin') ? path.dirname(origArg) : origArg);
  return Object.keys(SCENARIOS).sort((a, b) => b.length - a.length).find((s) => base.startsWith(`lock-${s}-`)) ?? null;
}

const USAGE = 'node tools/trace/p9/wpn16.mjs --scenario <wpn-missile|wpn-missile-sold|bomber|cobra|apc3> [--seed <n>] [--orig <run dir|ticks.bin>] [--ours <ours.json>]';

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const argv = process.argv.slice(2);
  const arg = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
  const origArg = arg('--orig', null);
  const scenario = arg('--scenario', inferScenario(origArg));
  const kind = KINDS[arg('--kind', null)] ? arg('--kind', null) : SCENARIOS[scenario];
  if (!kind) { console.error(USAGE); process.exit(2); }
  const seed = arg('--seed', '1');
  const defaultDir = scenario ? `out/trace/lock-${scenario}-s${seed}` : null;
  const origPath = origArg ? (origArg.endsWith('.bin') ? origArg : path.join(origArg, 'ticks.bin')) : path.join(defaultDir, 'ticks.bin');
  const oursPath = arg('--ours', origArg ? path.join(origArg.endsWith('.bin') ? path.dirname(origArg) : origArg, 'ours.json') : path.join(defaultDir, 'ours.json'));

  let orig = null, ours = null;
  if (fs.existsSync(origPath)) {
    const T = openTicks(origPath);
    try { orig = origProjectiles(T, kind); } finally { T.close(); }
  }
  if (fs.existsSync(oursPath)) ours = oursProjectiles(JSON.parse(fs.readFileSync(oursPath, 'utf8')), kind);

  const res = evaluate(orig, ours, kind);
  console.log('projectile | orig | ours | result');
  for (const r of res.rows) console.log(`${r.label} | ${r.o} | ${r.u} | ${r.pass ? 'PASS' : 'FAIL'}`);
  console.log(`\n${res.pass ? 'PASS' : 'FAIL'} WPN-16 (${kind}): ${res.detail}`);
  process.exitCode = res.pass ? 0 : 1;
}
