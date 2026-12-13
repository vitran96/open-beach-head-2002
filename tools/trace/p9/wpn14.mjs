#!/usr/bin/env node
// WPN-14 / WPN-15 / WPN-17: player missile compare, original (run dir: ticks.bin, extra.bin, optional sound.bin) vs ours (ours.json).
// Scenarios: wpn-missile (items 1-3: presses, rails, speed), wpn-missile-jet (item 4: missile-vs-jet < 300 sphere shatter + ExFar),
// wpn-missile-sold (item 5: soldier blast states 0x46..0x4A). Each scenario runs only its items.
// node tools/trace/p9/wpn14.mjs --scenario <name> [--seed <n>] [--orig <run dir>] [--ours <ours.json>] [--input <spec.json>]
// Exit 0 when every item of the scenario PASSes, 1 on any mismatch or missing data, 2 on usage error.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { open, openExtra } from './lib.mjs';
import { slotsOfKind } from '../layout.mjs';
import { parseSoundBin, origOneShots } from '../sound.mjs';

export const TOL = 1;                        // position / speed tolerance, units per tick
export const MISSILE_SLOTS = [0x1d6, 0x1d7]; // orig player missile entity slots (spec/analysis/trace-weapons.md section 3)
export const HIT_RADIUS = 300;               // missile-vs-jet 3D sphere shatter radius at Y >= 800 (SPEC-GAME-032)
export const BLAST_LO = 0x46, BLAST_HI = 0x4a; // orig soldier blast states (WPN-17)
export const OURS_BLAST = 8;                 // ours SO_BLAST (include/obh/game.h, SO_DEAD = 0)
export const EXFAR_LO = 0x32, EXFAR_HI = 0x35; // orig sound slots of ExFar.wav (tools/trace/sound.mjs)
export const SMOKE_OFF = 56 + (80 + 6 + 32 + 4) * 40, SMOKE_ROWS = 120;   // POOL_SMOKE in extra.bin (0x449700)
export const ITEMS = { 'wpn-missile': [1, 2, 3, 6], 'wpn-missile-jet': [4], 'wpn-missile-sold': [5] };
const NAMES = { 1: 'missile presses: AMMO -1 per press, same tick', 2: 'rails alternate, launch rail per press equal',
  3: `missile speed per tick within ${TOL} unit`, 4: 'missile-vs-jet < 300 sphere shatter + ExFar on the same tick',
  5: 'soldier blast states 0x46..0x4A: transition ticks equal', 6: 'missile smoke trail: POOL_SMOKE births per tick equal' };

// View = one side (orig or ours) behind the same small interface, so each item is a pure function.
// posAt(kind,t,slot) -> [x,y,z] | null, stateAt(kind,t,slot) -> state | null, slotsOf(kind), isBlast(state), ammo(t) -> int | null, exfar -> ticks | null.
export function origView(a) {   // a: { n, ent(t,s) -> {active,x,y,z}, st(t,s) -> {state}, ammo(t), exfar: ticks | null, smoke?: counts | null }
  const SLOTS = { missile: MISSILE_SLOTS, jet: slotsOfKind('jet'), soldier: slotsOfKind('infantry') };
  return {
    n: a.n, exfar: a.exfar, smoke: a.smoke ?? null,
    slotsOf: (kind) => SLOTS[kind] ?? [],
    posAt: (kind, t, s) => { const e = a.ent(t, s); return e.active > 0 ? [e.x, e.y, e.z] : null; },
    stateAt: (kind, t, s) => (a.ent(t, s).active > 0 ? a.st(t, s).state : null),
    isBlast: (st) => st >= BLAST_LO && st <= BLAST_HI,
    ammo: (t) => a.ammo(t),
  };
}

export function oursView(j) {   // j: ours.json (trace rows with entities[] and optional player.missiles, events[])
  const rows = j.trace ?? [];
  const byTick = rows.map((r) => new Map((r.entities ?? []).map((e) => [`${e.kind}|${e.slot}`, e])));
  const slots = {};
  for (const r of rows) for (const e of r.entities ?? []) (slots[e.kind] ??= new Set()).add(e.slot);
  const live = (kind, t, s) => { const e = byTick[t]?.get(`${kind}|${s}`); return e && e.active ? e : null; };
  const smoke = j.events ? Array.from({ length: rows.length }, () => 0) : null;
  if (smoke) for (const e of j.events) if (e.type === 'fx_smoke' && e.tick >= 0 && e.tick < rows.length) smoke[e.tick]++;
  return {
    n: rows.length, exfar: j.events ? j.events.filter((e) => e.type === 'snd_exfar').map((e) => e.tick) : null, smoke,
    slotsOf: (kind) => [...(slots[kind] ?? [])].sort((x, y) => x - y),
    posAt: (kind, t, s) => live(kind, t, s)?.pos ?? null,
    stateAt: (kind, t, s) => live(kind, t, s)?.state ?? null,
    isBlast: (st) => st === OURS_BLAST,
    ammo: (t) => rows[t]?.player?.missiles ?? null,
  };
}

// Runs of consecutive live ticks per slot: one flight = { slot, birth, track: [{tick, pos}] }.
export function flightsOf(v, kind) {
  const out = [], open = new Map(), slots = v.slotsOf(kind);
  for (let t = 0; t < v.n; t++) {
    const seen = new Set();
    for (const s of slots) {
      const p = v.posAt(kind, t, s);
      if (!p) continue;
      seen.add(s);
      const f = open.get(s) ?? { slot: s, birth: t, track: [] };
      f.track.push({ tick: t, pos: p }); open.set(s, f);
    }
    for (const [s, f] of open) if (!seen.has(s)) { out.push(f); open.delete(s); }
  }
  out.push(...open.values());
  return out.sort((a, b) => a.birth - b.birth || a.slot - b.slot);
}

// Pairs flights by birth tick, then by index among flights born on that tick (same rule as ai17).
export function pairByBirth(a, b) {
  const group = (xs) => xs.reduce((m, f) => m.set(f.birth, [...(m.get(f.birth) ?? []), f]), new Map());
  const ga = group(a), gb = group(b), out = [];
  for (const t of [...new Set([...ga.keys(), ...gb.keys()])].sort((x, y) => x - y)) {
    const A = ga.get(t) ?? [], B = gb.get(t) ?? [];
    for (let k = 0; k < Math.max(A.length, B.length); k++) out.push({ o: A[k] ?? null, u: B[k] ?? null });
  }
  return out;
}

const dist = (p, q) => Math.hypot(...p.map((c, k) => c - q[k]));
const fmtPos = (p) => p.map((c) => c.toFixed(1)).join(' ');
const row = (ok, text) => `${ok ? 'PASS' : 'FAIL'} ${text}`;

// Item 1: AMMO (missiles) drop per press. presses = input press ticks; every drop must be -1 and match the other side's tick.
export function ammoCheck(o, u, presses) {
  const drops = (v) => { const d = []; for (let t = 1; t < v.n; t++) { const a = v.ammo(t - 1), b = v.ammo(t); if (a == null || b == null) return null; if (a !== b) d.push({ tick: t, delta: b - a }); } return d; };
  const od = drops(o), ud = drops(u), lines = [];
  let ok = presses.length > 0 && od && ud && od.length === presses.length && ud.length === presses.length;
  const n = Math.max(presses.length, od?.length ?? 0, ud?.length ?? 0);
  for (let i = 0; i < n; i++) {
    const a = od?.[i], b = ud?.[i], good = a && b && a.delta === -1 && b.delta === -1 && a.tick === b.tick;
    ok = ok && good;
    lines.push(`  press #${i + 1} input tick ${presses[i] ?? 'none'} | orig drop ${a ? `t=${a.tick} d=${a.delta}` : 'none'} | ours drop ${b ? `t=${b.tick} d=${b.delta}` : 'none'} | ${good ? 'PASS' : 'FAIL'}`);
  }
  if (presses.length === 0) lines.push('  no press list (pass --input with the missile key events)');
  return { ok: !!ok, lines };
}

// Item 2: launch rail per press = sign of x at birth (+100 rail 1, -100 rail 0); sequences equal and alternating.
export function railCheck(o, u) {
  const rail = (f) => (f.track[0].pos[0] > 0 ? 1 : 0);
  const pairs = pairByBirth(flightsOf(o, 'missile'), flightsOf(u, 'missile'));
  let ok = pairs.length > 0; const lines = [];
  pairs.forEach(({ o: a, u: b }, i) => {
    const good = !!a && !!b && rail(a) === rail(b) && (i === 0 || (!!pairs[i - 1].o && !!pairs[i - 1].u && rail(a) !== rail(pairs[i - 1].o) && rail(b) !== rail(pairs[i - 1].u)));
    ok = ok && good;
    lines.push(`  launch #${i + 1} | orig t=${a?.birth ?? 'none'} rail ${a ? rail(a) : '-'} | ours t=${b?.birth ?? 'none'} rail ${b ? rail(b) : '-'} | ${good ? 'PASS' : 'FAIL'}`);
  });
  return { ok, lines };
}

// Item 3: per-tick position delta of each missile, paired flights, same length, every delta within TOL.
export function speedCheck(o, u) {
  const pairs = pairByBirth(flightsOf(o, 'missile'), flightsOf(u, 'missile'));
  let ok = pairs.length > 0; const lines = [];
  for (const { o: a, u: b } of pairs) {
    if (!a || !b || a.track.length !== b.track.length || a.birth !== b.birth) {
      ok = false; lines.push(`  flight orig t=${a?.birth ?? 'none'} len ${a?.track.length ?? 0} | ours t=${b?.birth ?? 'none'} len ${b?.track.length ?? 0} | FAIL (flight missing or length differs)`); continue;
    }
    let worst = 0, at = -1;
    for (let k = 1; k < a.track.length; k++) {
      const d = Math.abs(dist(a.track[k].pos, a.track[k - 1].pos) - dist(b.track[k].pos, b.track[k - 1].pos));
      if (d > worst) worst = d;
      if (d > TOL && at < 0) at = a.track[k].tick;
    }
    const good = at < 0;
    ok = ok && good;
    const sp = (f) => (f.track.length > 1 ? dist(f.track[1].pos, f.track[0].pos).toFixed(2) : '-');
    lines.push(`  flight t=${a.birth} len ${a.track.length} | orig step ${sp(a)} ours step ${sp(b)} | max diff ${worst.toFixed(3)}${good ? '' : ` first over at t=${at}`} | ${good ? 'PASS' : 'FAIL'}`);
  }
  return { ok, lines };
}

// Item 4: missile-vs-jet < 300 sphere shatter = jet and missile both end on the same tick t < v.n, with extrapolated
// tick-t positions within HIT_RADIUS (300, SPEC-GAME-032). Each such shatter needs the same slot and tick on both sides, and ExFar on that tick.
export function jetCheck(o, u) {
  const nextPos = (f) => { const a = f.track.at(-1).pos, b = f.track.length >= 2 ? f.track.at(-2).pos : a; return a.map((v, k) => v + (v - b[k])); };
  const shatters = (v) => {
    const ms = flightsOf(v, 'missile').filter((m) => m.track.at(-1).tick < v.n - 1);
    return flightsOf(v, 'jet').filter((j) => j.track.at(-1).tick < v.n - 1).flatMap((j) => {
      const tick = j.track.at(-1).tick + 1, jp = nextPos(j);
      const hit = ms.find((m) => m.track.at(-1).tick + 1 === tick && dist(nextPos(m), jp) < HIT_RADIUS);
      return hit ? [{ slot: j.slot, tick, dist: dist(nextPos(hit), jp) }] : [];
    });
  };
  const so = shatters(o), su = shatters(u), lines = [];
  const keys = [...new Set([...so, ...su].map((s) => `${s.slot}@${s.tick}`))].sort();
  let ok = keys.length > 0;
  for (const k of keys) {
    const a = so.find((s) => `${s.slot}@${s.tick}` === k), b = su.find((s) => `${s.slot}@${s.tick}` === k);
    const exO = o.exfar == null ? null : !!a && o.exfar.includes(a.tick), exU = !!b && (u.exfar?.includes(b.tick) ?? false);
    const good = !!a && !!b && exO === true && exU === true;
    ok = ok && good;
    lines.push(`  jet slot 0x${(a ?? b).slot.toString(16)} t=${a?.tick ?? 'none'}/${b?.tick ?? 'none'} dist ${(a ?? b).dist.toFixed(1)} | ExFar orig ${exO === null ? 'missing' : exO} ours ${exU} | ${good ? 'PASS' : 'FAIL'}`);
  }
  if (!keys.length) lines.push('  no missile-vs-jet < 300 shatter in either run');
  return { ok, lines };
}

// Item 5: per soldier slot, the ticks it enters and leaves the blast band. Sub-state values inside the band are not compared (ours has one blast state).
export function blastIntervals(v) {
  const open = new Map(), done = new Map(), slots = v.slotsOf('soldier');
  for (let t = 0; t < v.n; t++) for (const s of slots) {
    const st = v.stateAt('soldier', t, s), inb = st != null && v.isBlast(st);
    if (inb && !open.has(s)) open.set(s, { enter: t, exit: null, states: new Set() });
    if (inb) open.get(s)?.states.add(st);
    if (!inb && open.has(s)) { const iv = open.get(s); iv.exit = t; done.set(s, [...(done.get(s) ?? []), iv]); open.delete(s); }
  }
  for (const [s, iv] of open) { iv.exit = v.n; done.set(s, [...(done.get(s) ?? []), iv]); }
  return done;
}
export function soldierCheck(o, u) {
  const bo = blastIntervals(o), bu = blastIntervals(u), slots = [...new Set([...bo.keys(), ...bu.keys()])].sort((x, y) => x - y);
  const fmt = (ivs) => (ivs ?? []).map((iv) => `${iv.enter}-${iv.exit}`).join(' ') || 'none';
  const lines = []; let ok = slots.length > 0;
  for (const s of slots) {
    const a = bo.get(s) ?? [], b = bu.get(s) ?? [];
    const good = a.length > 0 && fmt(a) === fmt(b);
    ok = ok && good;
    const states = [...(a[0]?.states ?? [])].map((x) => `0x${x.toString(16)}`).join(',');
    lines.push(`  soldier slot 0x${s.toString(16)} | orig enter-exit ${fmt(a)} (states ${states || '-'}) | ours ${fmt(b)} | ${good ? 'PASS' : 'FAIL'}`);
  }
  if (!slots.length) lines.push('  no soldier entered a blast state in either run');
  return { ok, lines };
}

// Item 6: POOL_SMOKE births per tick (extra.bin 0x449700) vs ours fx_smoke events per tick.
export function smokeCheck(o, u) {
  if (!o.smoke || !u.smoke) return { ok: false, lines: ['  missing smoke data (orig extra.bin or ours events[])'] };
  const n = Math.min(o.n, u.n);
  let totO = 0, totU = 0, first = -1;
  for (let t = 0; t < n; t++) {
    totO += o.smoke[t]; totU += u.smoke[t];
    if (o.smoke[t] !== u.smoke[t] && first < 0) first = t;
  }
  const ok = totO > 0 && first < 0;
  const msg = first < 0 ? `orig ${totO} ours ${totU} (all ${n} ticks equal)` : `orig ${totO} ours ${totU} first diff at t=${first} (${o.smoke[first]} vs ${u.smoke[first]})`;
  return { ok, lines: [`  ${msg} | ${ok ? 'PASS' : 'FAIL'}`] };
}

// File adapters: orig run dir and ours.json. Missing ticks.bin / ours.json throws (caller prints it and exits 1).
export function openOrig(dir) {
  const T = open(path.join(dir, 'ticks.bin'));
  const xf = path.join(dir, 'extra.bin'), X = fs.existsSync(xf) ? openExtra(xf) : null;
  const sf = path.join(dir, 'sound.bin');
  const exfar = fs.existsSync(sf) ? origOneShots(parseSoundBin(sf).records).filter((r) => r.slot >= EXFAR_LO && r.slot <= EXFAR_HI).map((r) => r.tick) : null;
  let last = -1, buf = null;
  const R = (t) => { if (t !== last) { buf = T.tick(t); last = t; } return buf; };   // item loops walk t in order: one read per tick
  let lastX = -1, xbuf = null;
  const RX = (t) => { if (t !== lastX) { xbuf = X.rec(t); lastX = t; } return xbuf; };
  let smoke = null;
  if (X) {
    smoke = Array.from({ length: T.n }, () => 0);
    const prev = new Uint8Array(SMOKE_ROWS);
    for (let t = 0; t < Math.min(T.n, X.n); t++) {
      const r = RX(t);
      for (let k = 0; k < SMOKE_ROWS; k++) {
        const a = r.readInt32LE(SMOKE_OFF + k * 40) > 0 ? 1 : 0;
        if (a && !prev[k]) smoke[t]++;
        prev[k] = a;
      }
    }
  }
  const view = origView({
    n: T.n, exfar, smoke,
    ent: (t, s) => T.ent(R(t), s), st: (t, s) => T.st(R(t), s),
    ammo: (t) => (X ? X.g(RX(t)).ammo[2] : null),   // [bullets, shells, missiles, flares]
  });
  return { view, close: () => { T.close(); X?.close(); } };
}

export function pressTicks(spec) {
  return (spec?.events ?? []).filter((e) => ['m', 'M', 109, 77].includes(e.key)).map((e) => e.tick | 0);
}

export function runScenario(scenario, o, u, presses) {
  const fns = {
    1: () => ammoCheck(o, u, presses), 2: () => railCheck(o, u), 3: () => speedCheck(o, u),
    4: () => jetCheck(o, u), 5: () => soldierCheck(o, u), 6: () => smokeCheck(o, u),
  };
  return ITEMS[scenario].map((k) => ({ item: k, name: NAMES[k], ...fns[k]() }));
}

const USAGE = 'node tools/trace/p9/wpn14.mjs --scenario <wpn-missile|wpn-missile-jet|wpn-missile-sold> [--seed <n>] [--orig <run dir>] [--ours <ours.json>] [--input <spec.json>]   (--help: this text)\n'
  + 'items: wpn-missile = 1 2 3 (presses need --input), wpn-missile-jet = 4 (orig ExFar needs sound.bin in the run dir), wpn-missile-sold = 5';

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const argv = process.argv.slice(2), arg = (f) => (argv.includes(f) ? argv[argv.indexOf(f) + 1] : undefined);
  if (argv.includes('--help')) { console.log(USAGE); process.exit(0); }
  const scenario = arg('--scenario');
  if (!ITEMS[scenario]) { console.error(USAGE); process.exit(2); }
  const seed = arg('--seed') ?? '1';
  const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
  const dir = arg('--orig') ?? path.join(root, `out/trace/lock-${scenario}-s${seed}`);
  const oursFile = arg('--ours') ?? path.join(dir, 'ours.json');
  let code = 0;
  try {
    const presses = arg('--input') ? pressTicks(JSON.parse(fs.readFileSync(arg('--input'), 'utf8'))) : [];
    const ours = oursView(JSON.parse(fs.readFileSync(oursFile, 'utf8')));
    const orig = openOrig(dir);
    try {
      for (const r of runScenario(scenario, orig.view, ours, presses)) {
        console.log(row(r.ok, `ITEM ${r.item} ${r.name}`));
        for (const l of r.lines) console.log(l);
        if (!r.ok) code = 1;
      }
    } finally { orig.close(); }
  } catch (e) {
    console.error(`missing data: ${e.message}`);
    code = 1;
  }
  process.exitCode = code;
}
