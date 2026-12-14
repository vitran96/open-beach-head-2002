#!/usr/bin/env node
// DirectSound trace parser, sample<->EV_SND_* mapping, per-tick diff, and AUD-01..15 report (T2).
// CLI: node tools/trace/sound.mjs --level N [--ticks T] [--seed S] [--input FILE.json] [--run NAME] [--orig SOUND_BIN] [--ours OURS_JSON] [--out MD]
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { helpOnly } from '../../scripts/lib.mjs';
import { launch } from '../../scripts/ctl-client.mjs';
import { buildInputBin, compileInputSchedule } from './input.mjs';
import { ensureAssetDir } from './levels.mjs';
import { TRACE_HEADER_SIZE } from './layout.mjs';
import { parseTrace } from './decode.mjs';

export const SOUND_MAGIC = 'BH2S';
export const SOUND_VERSION = 1;
export const SOUND_RECORD_SIZE = 24;
export const SOUND_OP = Object.freeze({ PLAY: 1, SETVOL: 2, STOP: 3 });

// BH2.exe 0x424B40..0x425390 / src/engine/events.c:137-153 (eng_loops) + src/audio/audio_logic.c:5-15 (audio_loop_gain).
// Ground vehicles (Tank, APC1..3) skip state == 0 and GU_WRECK (98); aircraft check active && slot < 0xda only.
export const LOOP_GROUPS = Object.freeze([
  { slot: 0x14, wav: 'Tank.wav',   kinds: new Set(['tank']),                 limit: 6501,  shift: 0, ground: true },
  { slot: 0x15, wav: 'Truck.wav',  kinds: new Set(['apc1', 'apc2', 'apc3']), limit: 6501,  shift: 0, ground: true },
  { slot: 0x16, wav: 'Jet.wav',    kinds: new Set(['jet']),                  limit: 30001, shift: 3, ground: false },
  { slot: 0x17, wav: 'Bomber.wav', kinds: new Set(['bomber']),               limit: 18001, shift: 2, ground: false },
  { slot: 0x18, wav: 'Cobra.wav',  kinds: new Set(['cobra']),                limit: 18001, shift: 2, ground: false },
  { slot: 0x19, wav: 'CH53.wav',   kinds: new Set(['ch53']),                 limit: 18001, shift: 2, ground: false },
  { slot: 0x1a, wav: 'C130.wav',   kinds: new Set(['c130']),                 limit: 30001, shift: 3, ground: false },
]);
const LOOP_KINDS = LOOP_GROUPS.flatMap((g) => [...g.kinds]);

// Single source of truth: BH2.exe sound_dsbuffer_array (0x45FB20..0x45FC28, slots 0..66) <-> port EV_SND_* / loops.
// Source: spec/re/derived-2026-11-27-sound.md section 3.
export const SOUND_SLOTS = [
  { lo: 0x00, hi: 0x09, wav: 'AntiAir.wav',     event: 'snd_mg',        arg: 0, kind: 'oneshot' },
  { lo: 0x0a, hi: 0x13, wav: 'MachineGun.wav',  event: 'snd_mg',        arg: 1, kind: 'oneshot' },
  { lo: 0x14, hi: 0x14, wav: 'Tank.wav',        event: 'loop_tank',     arg: 0, kind: 'loop' },
  { lo: 0x15, hi: 0x15, wav: 'Truck.wav',       event: 'loop_apc',      arg: 1, kind: 'loop' },
  { lo: 0x16, hi: 0x16, wav: 'Jet.wav',         event: 'loop_jet',      arg: 2, kind: 'loop' },
  { lo: 0x17, hi: 0x17, wav: 'Bomber.wav',      event: 'loop_bomber',   arg: 3, kind: 'loop' },
  { lo: 0x18, hi: 0x18, wav: 'Cobra.wav',       event: 'loop_cobra',    arg: 4, kind: 'loop' },
  { lo: 0x19, hi: 0x19, wav: 'CH53.wav',        event: 'loop_ch53',     arg: 5, kind: 'loop' },
  { lo: 0x1a, hi: 0x1a, wav: 'C130.wav',        event: 'loop_c130',     arg: 6, kind: 'loop' },
  { lo: 0x1b, hi: 0x1b, wav: 'Prize.wav',       event: 'snd_prize',                kind: 'oneshot' },
  { lo: 0x1c, hi: 0x1c, wav: 'Metalbig.wav',    event: 'snd_armour',    args: [0, 1], kind: 'oneshot' },
  { lo: 0x1d, hi: 0x1d, wav: 'Metalshort.wav',  event: 'snd_armour',    args: [2, 3], kind: 'oneshot' },
  { lo: 0x1e, hi: 0x1e, wav: 'Ricocht1.wav',    event: 'snd_armour',    args: [4],    kind: 'oneshot' },
  { lo: 0x1f, hi: 0x1f, wav: 'Ricocht2.wav',    event: 'snd_armour',    args: [5],    kind: 'oneshot' },
  { lo: 0x20, hi: 0x21, wav: 'Ricocht3.wav',    event: 'snd_armour',    args: [6, 7], kind: 'oneshot' },
  { lo: 0x22, hi: 0x23, wav: 'Pistol.wav',      event: 'snd_pistol',               kind: 'oneshot' },
  { lo: 0x24, hi: 0x27, wav: 'Rifle.wav',       event: 'snd_rifle',                kind: 'oneshot' },
  { lo: 0x28, hi: 0x29, wav: 'Missile.wav',     event: 'snd_missile',              kind: 'oneshot' }, // 0x4205B9+3 = snd_flare
  { lo: 0x2a, hi: 0x2b, wav: 'CannonClose.wav', event: 'snd_cannon',               kind: 'oneshot' },
  { lo: 0x2c, hi: 0x2d, wav: 'CannonFar.wav',   event: 'snd_cannonfar',            kind: 'oneshot' },
  { lo: 0x2e, hi: 0x31, wav: 'ExClose.wav',     event: 'snd_exclose',              kind: 'oneshot' },
  { lo: 0x32, hi: 0x35, wav: 'ExFar.wav',       event: 'snd_exfar',                kind: 'oneshot' },
  { lo: 0x36, hi: 0x3b, wav: 'ExMuffle.wav',    event: 'snd_exmuffle',             kind: 'oneshot' },
  { lo: 0x3c, hi: 0x3d, wav: 'ExHit.wav',       event: 'snd_hitplayer',            kind: 'oneshot' },
  { lo: 0x3e, hi: 0x3e, wav: 'ExBig.wav',       event: 'snd_crash',                kind: 'oneshot' },
  { lo: 0x3f, hi: 0x3f, wav: 'Soldead1.wav',    event: 'snd_soldead',   arg: 0,    kind: 'oneshot' },
  { lo: 0x40, hi: 0x40, wav: 'Soldead2.wav',    event: 'snd_soldead',   arg: 1,    kind: 'oneshot' },
  { lo: 0x41, hi: 0x41, wav: 'Soldead3.wav',    event: 'snd_soldead',   arg: 2,    kind: 'oneshot' },
  { lo: 0x42, hi: 0x42, wav: 'Soldead4.wav',    event: 'snd_soldead',   arg: 3,    kind: 'oneshot' },
];

const ARMOUR_WAVS = ['Metalbig.wav', 'Metalbig.wav', 'Metalshort.wav', 'Metalshort.wav', 'Ricocht1.wav', 'Ricocht2.wav', 'Ricocht3.wav', 'Ricocht3.wav'];
const EVENT_WAV = Object.fromEntries(SOUND_SLOTS.filter((s) => s.kind === 'oneshot' && s.arg === undefined && !s.args).map((s) => [s.event, s.wav]));
EVENT_WAV.snd_flare = 'Missile.wav';
const SLOT_BY_WAV = new Map(SOUND_SLOTS.map((s) => [s.wav, s]));
const hex2 = (n) => `0x${n.toString(16).padStart(2, '0')}`;
export const slotLabel = (s) => (s.lo === s.hi ? hex2(s.lo) : `${hex2(s.lo)}..${hex2(s.hi)}`);

// Named known voice-count differences between orig sound.bin and ours EV_SND_* (SPEC-DEBUG-114).
export const KNOWN_VOICE_DIFFS = Object.freeze(
  Object.fromEntries(SOUND_SLOTS.filter((s) => s.kind === 'loop').map((s) => [s.wav, 'ours loops via eng_loops, no EV_SND_*'])),
);

export function slotInfo(slot) {
  return SOUND_SLOTS.find((s) => slot >= s.lo && slot <= s.hi) ?? null;
}

export function origEventOf(rec) {
  const info = slotInfo(rec.slot);
  if (!info) return { event: `unknown_${rec.slot}`, wav: 'unknown', kind: 'unknown' };
  let event = info.event;
  if (rec.slot >= 0x28 && rec.slot <= 0x29 && rec.caller >= 0x4205b9 && rec.caller <= 0x4205c4) event = 'snd_flare';
  return { event, wav: info.wav, kind: info.kind };
}

export function oursWavOf(type, arg = 0) {
  if (type === 'snd_mg') return arg ? 'MachineGun.wav' : 'AntiAir.wav';
  if (type === 'snd_armour') return ARMOUR_WAVS[arg & 7];
  if (type === 'snd_soldead') return `Soldead${(arg & 3) + 1}.wav`;
  return EVENT_WAV[type] ?? 'unknown';
}

export function parseSoundBin(bufOrPath) {
  const buf = typeof bufOrPath === 'string' ? readFileSync(bufOrPath) : bufOrPath;
  if (buf.length < 8) throw new Error('sound.bin too short');
  const magic = buf.subarray(0, 4).toString('ascii');
  if (magic !== SOUND_MAGIC) throw new Error(`bad sound.bin magic: ${magic}`);
  const version = buf.readUInt32LE(4);
  if (version !== SOUND_VERSION) throw new Error(`unsupported sound.bin version: ${version}`);
  const records = [];
  for (let off = 8; off + SOUND_RECORD_SIZE <= buf.length; off += SOUND_RECORD_SIZE) {
    records.push({
      tick: buf.readUInt32LE(off),
      slot: buf.readInt32LE(off + 4),
      op: buf.readUInt32LE(off + 8),
      flags: buf.readUInt32LE(off + 12),
      volume: buf.readInt32LE(off + 16),
      caller: buf.readUInt32LE(off + 20),
    });
  }
  return { version, records };
}

export function origOneShots(records) {
  return records
    .filter((r) => r.op === SOUND_OP.PLAY && r.flags === 0)
    .map((r) => {
      const m = origEventOf(r);
      return { tick: r.tick, slot: r.slot, event: m.event, wav: m.wav, volume: r.volume, caller: r.caller };
    });
}

export function oursOneShots(events) {
  return events
    .filter((e) => typeof e.type === 'string' && e.type.startsWith('snd_'))
    .map((e) => ({ tick: e.tick, event: e.type, arg: e.arg ?? 0, wav: oursWavOf(e.type, e.arg ?? 0) }));
}

const keyOf = (x) => `${x.event}:${x.wav}`;

export function diffSoundEvents(origRecordsOrParsed, oursEvents, { ticks = Infinity } = {}) {   // the original runs frames 0..ticks-1, so our step labelled `ticks` has no counterpart
  const records = Array.isArray(origRecordsOrParsed) ? origRecordsOrParsed : origRecordsOrParsed.records;
  const oShots = origOneShots(records);
  const uShots = oursOneShots(oursEvents).filter((x) => x.tick < ticks);

  const byTickO = new Map();
  const byTickU = new Map();
  for (const x of oShots) { if (!byTickO.has(x.tick)) byTickO.set(x.tick, []); byTickO.get(x.tick).push(x); }
  for (const x of uShots) { if (!byTickU.has(x.tick)) byTickU.set(x.tick, []); byTickU.get(x.tick).push(x); }

  const activeTicks = [...new Set([...byTickO.keys(), ...byTickU.keys()])].sort((a, b) => a - b);
  const byEvent = {};
  const bump = (ev, side) => {
    byEvent[ev] ??= { orig: 0, ours: 0, matched: 0 };
    byEvent[ev][side]++;
  };

  const diffs = [];
  let matchedCount = 0;
  for (const t of activeTicks) {
    const oList = (byTickO.get(t) ?? []).slice().sort((a, b) => keyOf(a).localeCompare(keyOf(b)));
    const uList = (byTickU.get(t) ?? []).slice().sort((a, b) => keyOf(a).localeCompare(keyOf(b)));
    for (const x of oList) bump(x.event, 'orig');
    for (const x of uList) bump(x.event, 'ours');

    const uPool = uList.slice();
    const missing = [];
    for (const x of oList) {
      const idx = uPool.findIndex((y) => keyOf(y) === keyOf(x));
      if (idx >= 0) {
        uPool.splice(idx, 1);
        matchedCount++;
        bump(x.event, 'matched');
      } else {
        missing.push(x);
      }
    }
    if (missing.length || uPool.length) diffs.push({ tick: t, orig: oList, ours: uList, missing, extra: uPool });
  }

  return { origCount: oShots.length, oursCount: uShots.length, matchedCount, diffs, byEvent, ok: diffs.length === 0 };
}

export function oursLoopVols(entities, { soundOn = true } = {}) {
  const vols = new Array(LOOP_GROUPS.length).fill(null);
  if (!soundOn || !entities) return vols;
  const minD = new Array(LOOP_GROUPS.length).fill(-1);
  for (const e of entities) {
    if (!e?.active || (e.slot !== undefined && e.slot >= 0xda)) continue;
    for (let i = 0; i < LOOP_GROUPS.length; i++) {
      const g = LOOP_GROUPS[i];
      if (!g.kinds.has(e.kind)) continue;
      if (g.ground && (e.state === 0 || e.state === 98)) break;
      const c = Math.max(Math.abs(e.pos[0]), Math.abs(e.pos[2]));
      if (minD[i] < 0 || c < minD[i]) minD[i] = c;
      break;
    }
  }
  for (let i = 0; i < LOOP_GROUPS.length; i++) {
    const d = minD[i];
    if (d >= 0 && d < LOOP_GROUPS[i].limit) {
      const id = Math.trunc(d), s = LOOP_GROUPS[i].shift;
      vols[i] = Math.max(-10000, i === 2 ? (-id) >> s : -(id >> s));   // Jet.wav uses (-d)>>3 (BH2.exe @ 0x424e63)
    }
  }
  return vols;
}

export function compareEngineLoops(origRecordsOrParsed, oursTrace, { ticks = Infinity, muted = false } = {}) {
  const records = Array.isArray(origRecordsOrParsed) ? origRecordsOrParsed : origRecordsOrParsed.records;
  const origByTS = new Map();
  for (const r of records) {
    if (r.slot < 0x14 || r.slot > 0x1a || r.tick >= ticks) continue;
    const k = `${r.tick}:${r.slot}`;
    if (r.op === SOUND_OP.SETVOL) origByTS.set(k, r.volume);
    else if (r.op === SOUND_OP.PLAY && r.flags === 1 && !origByTS.has(k)) origByTS.set(k, r.volume);
  }

  const oursByTick = new Map();
  for (const row of oursTrace ?? []) {
    if (row && row.tick >= 1 && row.tick < ticks) oursByTick.set(row.tick, row);
  }

  const activeTicks = new Set(oursByTick.keys());
  for (const k of origByTS.keys()) activeTicks.add(Number(k.split(':')[0]));

  const bySlot = LOOP_GROUPS.map((g) => ({ slot: g.slot, wav: g.wav, orig: 0, ours: 0, matched: 0, diffs: 0 }));
  const diffs = [];
  let origCount = 0, oursCount = 0, matched = 0, total = 0;

  for (const t of [...activeTicks].sort((a, b) => a - b)) {
    const row = oursByTick.get(t);
    const uVols = oursLoopVols(row?.entities, { soundOn: !muted && row?.soundOn !== false });
    for (let i = 0; i < LOOP_GROUPS.length; i++) {
      const g = LOOP_GROUPS[i];
      const origVol = origByTS.get(`${t}:${g.slot}`) ?? null;
      const oursVol = uVols[i];
      if (origVol === null && oursVol === null) continue;
      total++;
      if (origVol !== null) { origCount++; bySlot[i].orig++; }
      if (oursVol !== null) { oursCount++; bySlot[i].ours++; }
      if (origVol !== null && oursVol !== null && origVol === oursVol) {
        matched++;
        bySlot[i].matched++;
      } else {
        bySlot[i].diffs++;
        diffs.push({ tick: t, slot: g.slot, wav: g.wav, origVol, oursVol });
      }
    }
  }

  return { origCount, oursCount, matched, total, diffs, bySlot, ok: diffs.length === 0 };
}

export async function recordOursSound({ level, seed = 1, ticks = 300, inputSpec = null, assetDir }) {
  const resolvedAssets = assetDir ?? ensureAssetDir();
  const prevAsset = process.env.BH_ASSET_DIR;
  process.env.BH_ASSET_DIR = path.resolve(resolvedAssets);
  const tag = `snd-${process.pid}-${Date.now()}`;
  const g = await launch({ level, seed, sock: `out/ctl/${tag}.sock`, logFile: `out/trace/${tag}.log` });
  if (prevAsset === undefined) delete process.env.BH_ASSET_DIR;
  else process.env.BH_ASSET_DIR = prevAsset;

  const { fireTicks, aimAtTick, keysAtTick } = compileInputSchedule(ticks, inputSpec, { tickOffset: -1 });

  const events = [];
  const trace = [];
  let since = 0, finalRng = null, soundOn = true;
  const offSub = g.onPush((m) => {
    if (m.event === 'entities') trace.push({ tick: m.tick, entities: m.entities ?? [], soundOn });
  });
  try {
    await g.call('hello');
    await g.call('pause', { on: true });
    await g.call('level', { n: level, seed });
    await g.call('subscribe', { kinds: LOOP_KINDS, every: 1 });
    let prevAimNonZero = false;
    for (let t = 0; t < ticks; t++) {
      const inp = { ticks: 1 };
      let hasInp = false;
      if (fireTicks.has(t)) { inp['game.fire'] = true; hasInp = true; }
      const aim = aimAtTick.get(t);
      if (aim) {
        inp['game.aim_x'] = aim.dx; inp['game.aim_y'] = aim.dy; hasInp = true;
        prevAimNonZero = (aim.dx !== 0 || aim.dy !== 0);
      } else if (prevAimNonZero) {
        inp['game.aim_x'] = 0; inp['game.aim_y'] = 0; hasInp = true;
        prevAimNonZero = false;
      }
      for (const k of keysAtTick.get(t) ?? []) {
        inp[`game.${k}`] = true; hasInp = true;
        if (k === 'sound_toggle') soundOn = !soundOn;
      }
      if (hasInp) await g.call('input', inp);
      if (t === finalRngStep(ticks)) {
        const st = await g.call('state').catch(() => null);
        if (st && typeof st.rng === 'number') finalRng = st.rng >>> 0;
      }
      await g.call('step', { n: 1 });
      if ((t + 1) % 100 === 0 || t + 1 === ticks) {
        const res = await g.call('events', { since });
        for (const e of res.events ?? []) {
          events.push(e);
          if (e.tick > since) since = e.tick;
        }
      }
    }
    await g.call('unsubscribe').catch(() => {});
    await g.call('quit').catch(() => {});
  } finally {
    offSub();
    g.close();
    g.kill();
  }
  return { level, seed, ticks, events, trace, finalRng };
}

export function summarizeVoices(records, oursEvents = [], { ticks = Infinity } = {}) {
  const seenBySlot = new Set(records.map((r) => r.slot));
  const uShots = oursOneShots(oursEvents).filter((x) => x.tick < ticks);
  const groups = SOUND_SLOTS.map((s) => {
    const capacity = s.hi - s.lo + 1;
    let observed = 0;
    for (let slot = s.lo; slot <= s.hi; slot++) if (seenBySlot.has(slot)) observed++;
    const plays = records.filter((r) => r.slot >= s.lo && r.slot <= s.hi && r.op === SOUND_OP.PLAY && r.tick < ticks).length;
    const oursPlays = uShots.filter((x) => x.wav === s.wav).length;
    const oursObserved = s.kind === 'oneshot' ? Math.min(oursPlays, capacity) : 0;
    return { wav: s.wav, slot: slotLabel(s), kind: s.kind, lo: s.lo, hi: s.hi, capacity, observed, plays, oursObserved, oursPlays };
  });
  const oursObservedTotal = groups.reduce((a, g) => a + g.oursObserved, 0);
  return { observedTotal: seenBySlot.size, oursObservedTotal, totalSlots: 67, groups };
}

export function compareVoiceWindows(origRecords, oursEvents, { ticks = Infinity, knownDiffs = KNOWN_VOICE_DIFFS } = {}) {
  const byTickSlot = new Map();
  const bump = (tick, s, side) => {
    const k = `${tick}:${s.lo}`;
    let row = byTickSlot.get(k);
    if (!row) {
      row = { tick, slot: slotLabel(s), lo: s.lo, hi: s.hi, wav: s.wav, kind: s.kind, orig: 0, ours: 0 };
      byTickSlot.set(k, row);
    }
    row[side]++;
  };

  for (const r of origRecords) {
    if (r.op !== SOUND_OP.PLAY || r.tick >= ticks) continue;
    const s = slotInfo(r.slot);
    if (s) bump(r.tick, s, 'orig');
  }
  for (const x of oursOneShots(oursEvents)) {
    if (x.tick >= ticks) continue;
    const s = SLOT_BY_WAV.get(x.wav) ?? { lo: -1, hi: -1, wav: `${x.event}:unknown`, kind: 'unknown' };
    bump(x.tick, s, 'ours');
  }

  const windows = [...byTickSlot.values()]
    .sort((a, b) => a.tick - b.tick || a.lo - b.lo)
    .map((w) => {
      const equal = w.orig === w.ours;
      const reason = !equal ? (knownDiffs[w.wav] ?? null) : null;
      return { ...w, equal, knownDiff: Boolean(reason), reason };
    });
  const diffs = windows.filter((w) => !w.equal);
  const known = diffs.filter((w) => w.knownDiff);
  const unnamed = diffs.filter((w) => !w.knownDiff);
  return { windows, diffs, known, unnamed, ok: unnamed.length === 0 };
}

export function summarizeSetVol(records) {
  const bySlot = new Map();
  for (const r of records) {
    if (r.op !== SOUND_OP.SETVOL) continue;
    const cur = bySlot.get(r.slot) ?? { slot: r.slot, wav: slotInfo(r.slot)?.wav ?? `slot_${r.slot}`, count: 0, min: r.volume, max: r.volume };
    cur.count++;
    if (r.volume < cur.min) cur.min = r.volume;
    if (r.volume > cur.max) cur.max = r.volume;
    bySlot.set(r.slot, cur);
  }
  const soldead = [];
  for (const s of [0x3f, 0x40, 0x41, 0x42]) {
    const plays = records.filter((r) => r.slot === s && r.op === SOUND_OP.PLAY);
    if (plays.length) soldead.push({ slot: s, wav: slotInfo(s).wav, count: plays.length, volumes: [...new Set(plays.map((p) => p.volume))] });
  }
  return { setVols: [...bySlot.values()].sort((a, b) => a.slot - b.slot), soldead };
}

export function summarizeAudRows(runs) {
  const allOrig = runs.flatMap((r) => r.origRecords);
  const allOrigWin = runs.flatMap((r) => r.origRecords.filter((x) => x.tick < (r.ticks ?? Infinity)));
  const allOursWin = runs.flatMap((r) => r.oursEvents.filter((x) => x.tick < (r.ticks ?? Infinity)));
  const allDiffs = runs.map((r) => r.diff);
  const mergeEv = (ev) => allDiffs.reduce((a, d) => {
    const s = d.byEvent[ev];
    if (!s) return a;
    return { orig: a.orig + s.orig, ours: a.ours + s.ours, matched: a.matched + s.matched };
  }, { orig: 0, ours: 0, matched: 0 });
  const fmtEv = (ev) => {
    const s = mergeEv(ev);
    return `${ev} ${s.matched}/${s.orig} orig (${s.ours} ours)`;
  };
  const diffSummary = (events) => {
    let orig = 0, ours = 0, matched = 0;
    for (const ev of events) { const s = mergeEv(ev); orig += s.orig; ours += s.ours; matched += s.matched; }
    return !orig && !ours ? 'not triggered' : (orig === matched && ours === matched ? 'match' : 'DIFF');
  };
  const loops = allOrig.filter((r) => r.slot >= 0x14 && r.slot <= 0x1a);
  const loopSlots = [...new Set(loops.map((r) => slotInfo(r.slot)?.wav))].filter(Boolean);
  const loopDiffs = runs.map((r) => r.loopDiff ?? (r.oursTrace ? compareEngineLoops(r.origRecords, r.oursTrace, { ticks: r.ticks ?? Infinity, muted: Boolean(r.muted) }) : null)).filter(Boolean);
  let aud05Result, aud05Detail;
  if (loopDiffs.length) {
    const matched = loopDiffs.reduce((a, d) => a + d.matched, 0);
    const total = loopDiffs.reduce((a, d) => a + d.total, 0);
    const diffs = loopDiffs.flatMap((d) => d.diffs);
    const slotStr = LOOP_GROUPS.map((g, i) => {
      const m = loopDiffs.reduce((a, d) => a + d.bySlot[i].matched, 0);
      const t = loopDiffs.reduce((a, d) => a + d.bySlot[i].matched + d.bySlot[i].diffs, 0);
      return t ? `${g.wav.replace('.wav', '')} ${m}/${t}` : null;
    }).filter(Boolean).join(', ');
    aud05Result = !total ? 'not triggered' : (!diffs.length ? 'match' : 'DIFF');
    aud05Detail = !total ? 'no vehicles entered loop radius' : `${matched}/${total} active loop ticks match (${slotStr})${diffs.length ? `; first diff: tick ${diffs[0].tick} ${diffs[0].wav} orig=${diffs[0].origVol} ours=${diffs[0].oursVol}` : ''}`;
  } else {
    aud05Result = loops.length ? 'traced (orig only)' : 'not triggered';
    aud05Detail = loops.length ? `${loopSlots.join(', ')}: ${loops.filter((r) => r.op === 1).length} Play(loop), ${loops.filter((r) => r.op === 2).length} SetVol, ${loops.filter((r) => r.op === 3).length} Stop (ours loops via eng_loops, no EV_SND_*)` : 'no vehicles entered loop radius';
  }
  const setVols = allOrig.filter((r) => r.op === SOUND_OP.SETVOL);
  const crashPlays = origOneShots(allOrig).filter((r) => r.event === 'snd_crash');
  const voices = summarizeVoices(allOrigWin, allOursWin);
  const voiceGroups = voices.groups.filter((g) => g.observed > 0 && g.capacity > 1).map((g) => `${g.wav.replace('.wav', '')} ${g.observed}/${g.capacity} (ours ${g.oursObserved}/${g.capacity})`).join(', ');
  const voiceWin = runs.map((r) => ({ run: r.name, ...(r.voiceWindows ?? compareVoiceWindows(r.origRecords, r.oursEvents, { ticks: r.ticks ?? Infinity })) }));
  const unnamedVoiceDiffs = voiceWin.flatMap((vw) => vw.unnamed);
  const knownVoiceDiffs = voiceWin.flatMap((vw) => vw.known);
  const aud03Result = unnamedVoiceDiffs.length ? 'DIFF' : (voices.observedTotal || voices.oursObservedTotal ? (knownVoiceDiffs.length ? 'match (known diffs)' : 'match') : 'not triggered');
  const aud03Known = knownVoiceDiffs.length ? `; known diffs: ${[...new Set(knownVoiceDiffs.map((d) => `${d.wav} (${d.reason})`))].join(', ')}` : '';
  const setVolSummary = summarizeSetVol(allOrig);
  const solDeads = origOneShots(allOrig).filter((r) => r.event === 'snd_soldead');
  const oursSolDeads = runs.flatMap((r) => oursOneShots(r.oursEvents).filter((x) => x.event === 'snd_soldead'));
  const solVariantStr = ['Soldead1.wav', 'Soldead2.wav', 'Soldead3.wav', 'Soldead4.wav']
    .map((w) => {
      const o = solDeads.filter((x) => x.wav === w).length;
      const u = oursSolDeads.filter((x) => x.wav === w).length;
      return o || u ? `${w.replace('.wav', '')}:${o}/${u}` : null;
    })
    .filter(Boolean)
    .join(', ');
  const sStops = allOrig.filter((r) => r.op === SOUND_OP.STOP && r.caller >= 0x4017a1 && r.caller <= 0x401815);
  const pStops = allOrig.filter((r) => r.op === SOUND_OP.STOP && r.caller >= 0x401707 && r.caller <= 0x401775);
  const sRun = runs.find((r) => r.origRecords.some((x) => x.op === SOUND_OP.STOP && x.caller >= 0x4017a1 && x.caller <= 0x401815));
  const pRun = runs.find((r) => r.origRecords.some((x) => x.op === SOUND_OP.STOP && x.caller >= 0x401707 && x.caller <= 0x401775));
  const mutedRun = runs.find((r) => r.muted || /-muted$/.test(r.name));
  const mutedDetail = mutedRun
    ? `${mutedRun.name}: ${mutedRun.diff.origCount} orig / ${mutedRun.diff.oursCount} ours one-shots` +
      (mutedRun.origFinalRng != null && mutedRun.oursFinalRng != null
        ? `; rng ${mutedRun.origFinalRng === mutedRun.oursFinalRng ? 'match' : `diff (${mutedRun.origFinalRng} vs ${mutedRun.oursFinalRng})`}`
        : '')
    : 'requires sound-off combat run comparison';
  const mutedOk = mutedRun && mutedRun.diff.origCount === 0 && mutedRun.diff.oursCount === 0 &&
    (mutedRun.origFinalRng == null || mutedRun.oursFinalRng == null || mutedRun.origFinalRng === mutedRun.oursFinalRng);
  const sDiffDetail = sRun
    ? `orig Stop x${sStops.length} (0x4017a4..0x401810) and suppressed Play; ${sRun.diff.ok ? `ours matched ${sRun.diff.matchedCount}/${sRun.diff.origCount} (0 EV_SND_* while muted)` : `ours emitted ${sRun.diff.oursCount} EV_SND_* (${sRun.diff.origCount} orig)`}`
    : 'no S-key toggle in run';
  const setVolDetail = [
    ...setVolSummary.setVols.map((v) => `${v.wav.replace('.wav', '')}[${v.min}..${v.max}]x${v.count}`),
    ...(setVolSummary.soldead.length ? [`Soldead(${setVolSummary.soldead.map((s) => `${s.wav.replace('.wav', '')}=${s.volumes.join(',')}`).join(' ')})`] : []),
  ].join('; ') || 'none';

  return [
    { id: 'AUD-01', item: 'Front-end music (preludio.xm / Menu.xm)', result: 'not traced', detail: 'BH2002.exe only (BH2.exe has 0 music refs)' },
    { id: 'AUD-02', item: 'Menu.xm pattern loop 12..31', result: 'not traced', detail: 'BH2002.exe only' },
    { id: 'AUD-03', item: 'Sound set and voice counts (slots 0..66)', result: aud03Result, detail: `${voices.observedTotal}/${voices.totalSlots} slots observed (orig), ${voices.oursObservedTotal}/${voices.totalSlots} (ours)${voiceGroups ? ` (${voiceGroups})` : ''}${aud03Known}` },
    { id: 'AUD-04', item: 'Explosion sample by distance (ExClose/ExFar/ExMuffle)', result: diffSummary(['snd_exclose', 'snd_exfar', 'snd_exmuffle']), detail: ['snd_exclose', 'snd_exfar', 'snd_exmuffle'].map(fmtEv).join('; ') },
    { id: 'AUD-05', item: 'Engine loops with distance gain', result: aud05Result, detail: aud05Detail },
    { id: 'AUD-06', item: 'Kill sounds (ExFar instant kill, ExBig crash)', result: diffSummary(['snd_exfar', 'snd_crash']), detail: `${fmtEv('snd_exfar')}; ${fmtEv('snd_crash')}${crashPlays.length ? ` (vols: ${crashPlays.map((x) => x.volume).join(',')})` : ''}` },
    { id: 'AUD-07', item: 'Bullet on armour (ricochet pick)', result: diffSummary(['snd_armour']), detail: fmtEv('snd_armour') },
    { id: 'AUD-08', item: 'Soldier death variants & AltGun sample', result: diffSummary(['snd_soldead', 'snd_mg']), detail: `${fmtEv('snd_mg')}; ${fmtEv('snd_soldead')}${solVariantStr ? ` (${solVariantStr})` : ''}` },
    { id: 'AUD-09', item: 'Weapon sounds (MG, cannon, pistol, missile, flare)', result: diffSummary(['snd_mg', 'snd_cannon', 'snd_pistol', 'snd_missile', 'snd_flare', 'snd_cannonfar', 'snd_rifle']), detail: ['snd_mg', 'snd_cannon', 'snd_pistol', 'snd_missile', 'snd_flare', 'snd_cannonfar', 'snd_rifle'].filter((e) => { const s = mergeEv(e); return s.orig || s.ours; }).map(fmtEv).join('; ') || 'none triggered' },
    { id: 'AUD-10', item: 'Sound-gated armour & soldier death rolls', result: mutedRun ? (mutedOk ? 'match' : 'DIFF') : 'not traced', detail: mutedDetail },
    { id: 'AUD-11', item: 'S key / Fx option stops all sound', result: sStops.length ? (sRun && !sRun.diff.ok ? 'DIFF' : 'match') : 'not triggered', detail: sDiffDetail },
    { id: 'AUD-12', item: 'P pause freezes playing sounds', result: pStops.length ? (pRun && pRun.diff.ok ? 'match' : 'traced (orig)') : 'not triggered', detail: pStops.length ? `orig Stop x${pStops.length} on loops 0x14..0x1A (0x40170a..0x401770)${pRun ? `; ours ${pRun.diff.matchedCount}/${pRun.diff.origCount}` : ''}` : 'no P-key pause in run' },
    { id: 'AUD-13', item: 'Menu sounds (sonidos.dat 2/0/3)', result: 'not traced', detail: 'BH2002.exe only' },
    { id: 'AUD-14', item: 'Music during final card', result: 'not traced', detail: 'BH2002.exe only' },
    { id: 'AUD-15', item: 'Per-sample trim & master volume', result: setVols.length || solDeads.length ? 'traced (orig)' : 'not triggered', detail: setVolDetail },
  ];
}

export function formatSoundReport(runs, audRows = summarizeAudRows(runs)) {
  const allOrigWin = runs.flatMap((r) => r.origRecords.filter((x) => x.tick < (r.ticks ?? Infinity)));
  const allOursWin = runs.flatMap((r) => r.oursEvents.filter((x) => x.tick < (r.ticks ?? Infinity)));
  const voices = summarizeVoices(allOrigWin, allOursWin);
  const activeGroups = voices.groups.filter((g) => g.observed > 0 || g.oursObserved > 0 || g.plays > 0 || g.oursPlays > 0);
  const winRows = runs.flatMap((r) => {
    const vw = r.voiceWindows ?? compareVoiceWindows(r.origRecords, r.oursEvents, { ticks: r.ticks ?? Infinity });
    return vw.windows.map((w) => ({ run: r.name, ...w }));
  });
  const lines = [
    '# Sound Trace Comparison (`T2`)',
    '',
    '- Hook: `BH2.exe @ 0x401321` (`CALL 0x42AC3C`) -> COM `IDirectSoundBuffer` vtable (`+0x30` Play, `+0x3C` SetVolume, `+0x48` Stop) logged to `sound.bin` (`BH2S` v1).',
    '- Port: `EV_SND_*` events per tick via `ctl-client` (`events` command).',
    '',
    '## Run summary',
    '',
    '| Run | Level | Seed | Ticks | Orig one-shots | Ours `EV_SND_*` | Matched | Diffs |',
    '|---|---|---|---|---|---|---|---|',
    ...runs.map((r) => `| ${r.name} | ${r.level} | ${r.seed} | ${r.ticks} | ${r.diff.origCount} | ${r.diff.oursCount} | ${r.diff.matchedCount} | ${r.diff.diffs.length} |`),
    '',
    '## `AUD-01..15` status',
    '',
    '| ID | Item | Trace result | Detail |',
    '|---|---|---|---|',
    ...audRows.map((a) => `| ${a.id} | ${a.item} | ${a.result} | ${a.detail.replace(/\|/g, '/')} |`),
    '',
    '## Voice counts per slot',
    '',
    '| Slot | Sample | Kind | Cap | Orig voices | Ours voices | Orig plays | Ours plays | Status |',
    '|---|---|---|---|---|---|---|---|---|',
    ...activeGroups.map((g) => {
      const hasTickDiff = winRows.some((w) => w.lo === g.lo && !w.equal);
      const known = KNOWN_VOICE_DIFFS[g.wav];
      const st = !hasTickDiff ? 'match' : (known ? `known diff: ${known}` : 'DIFF');
      return `| ${g.slot} | ${g.wav} | ${g.kind} | ${g.capacity} | ${g.observed} | ${g.oursObserved} | ${g.plays} | ${g.oursPlays} | ${st} |`;
    }),
    '',
    '## Voice counts per tick window (1 tick)',
    '',
    '| Run | Tick | Slot | Sample | Orig voices | Ours voices | Status |',
    '|---|---|---|---|---|---|---|',
    ...winRows.map((w) => {
      const st = w.equal ? 'match' : (w.knownDiff ? `known diff: ${w.reason}` : 'DIFF');
      return `| ${w.run} | ${w.tick} | ${w.slot} | ${w.wav} | ${w.orig} | ${w.ours} | ${st} |`;
    }),
    '',
  ];
  for (const r of runs) {
    if (!r.diff.diffs.length) continue;
    lines.push(`## Mismatches in \`${r.name}\` (first 20)`, '');
    lines.push('| Tick | Orig (`event:wav`) | Ours (`event:wav`) |');
    lines.push('|---|---|---|');
    for (const d of r.diff.diffs.slice(0, 20)) {
      lines.push(`| ${d.tick} | ${d.orig.map(keyOf).join(', ') || '-'} | ${d.ours.map(keyOf).join(', ') || '-'} |`);
    }
    lines.push('');
  }
  for (const r of runs) {
    if (!r.loopDiff?.diffs.length) continue;
    lines.push(`## Engine loop diffs in \`${r.name}\` (first 20)`, '');
    lines.push('| Tick | Slot | Sample | Orig dB*100 | Ours dB*100 |');
    lines.push('|---|---|---|---|---|');
    for (const d of r.loopDiff.diffs.slice(0, 20)) {
      lines.push(`| ${d.tick} | ${hex2(d.slot)} | ${d.wav} | ${d.origVol ?? '-'} | ${d.oursVol ?? '-'} |`);
    }
    lines.push('');
  }
  return lines.join('\n');
}

export const DEFAULT_SUITE = [
  {
    run: 'snd-l1-weapons', level: 1, seed: 1, ticks: 160,
    inputSpec: { ticks: 160, events: [{ tick: 5, lbutton: 1, duration: 5 }, { tick: 15, key: ' ' }, { tick: 20, lbutton: 1, duration: 2 }, { tick: 28, key: 'g' }, { tick: 32, lbutton: 1, duration: 2 }, { tick: 38, key: 'm' }] },
  },
  {
    run: 'snd-l24-weapons', level: 24, seed: 1, ticks: 100,
    inputSpec: { ticks: 100, events: [{ tick: 5, lbutton: 1, duration: 10 }, { tick: 20, key: 'f' }, { tick: 25, dy: 80, duration: 1 }, { tick: 30, key: ' ' }, { tick: 35, lbutton: 1, duration: 2 }, { tick: 45, key: 'm' }] },
  },
  { run: 'snd-l1-combat', level: 1, seed: 1, ticks: 1500, inputSpec: null },
  { run: 'snd-l4-combat', level: 4, seed: 1, ticks: 1000, inputSpec: null },
  {
    run: 'snd-l4-combat-muted', level: 4, seed: 1, ticks: 1000, muted: true,
    inputSpec: { ticks: 1000, events: [{ tick: 1, key: 's' }] },
  },
  {
    run: 'snd-l1-s', level: 1, seed: 1, ticks: 35,
    inputSpec: { ticks: 35, events: [{ tick: 5, lbutton: 1, duration: 5 }, { tick: 12, key: 's' }, { tick: 15, lbutton: 1, duration: 5 }, { tick: 25, key: 's' }, { tick: 28, lbutton: 1, duration: 5 }] },
  },
  {
    run: 'snd-l1-sp', level: 1, seed: 1, ticks: 39,
    inputSpec: { ticks: 39, events: [{ tick: 5, lbutton: 1, duration: 5 }, { tick: 12, key: 's' }, { tick: 15, lbutton: 1, duration: 5 }, { tick: 25, key: 's' }, { tick: 28, lbutton: 1, duration: 5 }, { tick: 38, key: 'p' }] },
  },
  {
    run: 'snd-l3-soldead', level: 3, seed: 2, ticks: 1700,
    inputSpec: { ticks: 1700, events: [{ tick: 1550, dx: -10, dy: 110, lbutton: 1, duration: 15 }, { tick: 1565, dx: 20, dy: 110, lbutton: 1, duration: 130 }] },
  },
  { run: 'lvl-55-s3', level: 55, seed: 3, ticks: 1185, inputSpec: null },
];

export function parseArgs(argv) {
  const opt = (n) => { const i = argv.indexOf(`--${n}`); return i >= 0 ? argv[i + 1] : undefined; };
  const batch = argv.includes('--batch') || (!opt('level') && !opt('orig') && !opt('ours'));
  const level = Number(opt('level') ?? 1);
  const seed = Number(opt('seed') ?? 1);
  const ticks = Number(opt('ticks') ?? 120);
  const input = opt('input');
  const run = opt('run') ?? `snd-l${level}-s${seed}`;
  const orig = opt('orig');
  const ours = opt('ours');
  const out = opt('out');
  if (!Number.isInteger(level) || level < 1 || level > 99) throw new Error(`invalid level: ${level}`);
  if (!Number.isInteger(seed) || seed < 0) throw new Error(`invalid seed: ${seed}`);
  if (!Number.isInteger(ticks) || ticks < 1) throw new Error(`invalid ticks: ${ticks}`);
  return { batch, level, seed, ticks, input, run, orig, ours, out };
}

/* The loop steps once per tick from t = 0, so the state read at iteration ticks-1 is after ticks-1 steps: the probe's last ticks.bin record (taken before each tick, record k = after k ticks). */
export function finalRngStep(ticks) { return ticks - 1; }

export async function runSoundTrace(opts) {
  const inputSpec = opts.inputSpec ?? (opts.input ? JSON.parse(readFileSync(opts.input, 'utf8')) : null);
  const ticks = inputSpec?.ticks ?? opts.ticks;
  const cached = path.resolve('out/trace', opts.run, 'sound.bin');
  let soundBin = opts.orig ?? (opts.reuse && existsSync(cached) ? cached : null);
  if (!soundBin) {
    const runDir = path.resolve('out/trace', opts.run);
    mkdirSync(runDir, { recursive: true });
    const probeArgs = [
      'tools/bh2-probe/run.mjs',
      '--level', String(opts.level),
      '--seed', String(opts.seed),
      '--ticks', String(ticks),
      '--run', opts.run,
      '--timeout', String(Math.max(120, Math.ceil(ticks / 4))),
    ];
    if (inputSpec) {
      const inBin = path.resolve('out/trace', `${opts.run}.bh2i`);
      writeFileSync(inBin, buildInputBin({ ...inputSpec, ticks }));
      probeArgs.push('--input', inBin);
    }
    execFileSync(process.execPath, probeArgs, { stdio: 'inherit' });
    soundBin = path.join(runDir, 'sound.bin');
  }
  if (!existsSync(soundBin)) throw new Error(`missing sound.bin: ${soundBin}`);
  const parsed = parseSoundBin(soundBin);
  const ticksBin = path.join(path.dirname(soundBin), 'ticks.bin');
  let origFinalRng = null;
  if (existsSync(ticksBin)) {
    const tbuf = readFileSync(ticksBin);
    const hdr = parseTrace(tbuf);
    if (hdr.tickCount > 0) origFinalRng = tbuf.readUInt32LE(TRACE_HEADER_SIZE + (hdr.tickCount - 1) * hdr.recordSize + 4);
  }
  let ours;
  if (opts.ours) {
    if (!existsSync(opts.ours)) throw new Error(`missing ours json: ${opts.ours}`);
    const data = JSON.parse(readFileSync(opts.ours, 'utf8'));
    const events = Array.isArray(data) ? data : (data.events ?? []);
    ours = { events, trace: Array.isArray(data) ? null : (data.trace ?? null), finalRng: data.finalRng ?? null };
  } else {
    ours = await recordOursSound({ level: opts.level, seed: opts.seed, ticks, inputSpec });
  }
  const diff = diffSoundEvents(parsed.records, ours.events, { ticks });
  const voiceWindows = compareVoiceWindows(parsed.records, ours.events, { ticks });
  const loopDiff = ours.trace ? compareEngineLoops(parsed.records, ours.trace, { ticks, muted: Boolean(opts.muted) }) : null;
  return { name: opts.run, level: opts.level, seed: opts.seed, ticks, muted: Boolean(opts.muted), origRecords: parsed.records, oursEvents: ours.events, oursTrace: ours.trace ?? null, origFinalRng, oursFinalRng: ours.finalRng, diff, voiceWindows, loopDiff };
}

if (process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1]) {
  helpOnly(import.meta.url);
  const opts = parseArgs(process.argv.slice(2));
  const runs = opts.batch
    ? await (async () => { const out = []; for (const s of DEFAULT_SUITE) out.push(await runSoundTrace({ ...s, reuse: true })); return out; })()
    : [await runSoundTrace(opts)];
  const report = formatSoundReport(runs);
  if (opts.out) {
    mkdirSync(path.dirname(opts.out), { recursive: true });
    writeFileSync(opts.out, report);
    console.log(`wrote ${opts.out}`);
  } else {
    console.log(report);
  }
  const unnamed = runs.flatMap((r) => r.voiceWindows.unnamed.map((d) => `${r.name} tick ${d.tick} slot ${d.slot} (${d.wav}): orig ${d.orig} vs ours ${d.ours}`));
  if (unnamed.length) {
    console.error(`voice-count diff:\n${unnamed.join('\n')}`);
    process.exitCode = 1;
  }
}
