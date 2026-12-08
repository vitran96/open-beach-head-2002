#!/usr/bin/env node
// Convert a JSON input script to a binary BH2I file for bh2-probe (FT-06).
// JSON format: { ticks: N, events?: [{ tick, dx?, dy?, lbutton?, key?, hold? }], pokes?: [{ tick, addr, val }] }
// hold (with key): the probe waits PAUSE_HOLD_MS wall-clock after the key and presses it again. The ours side reads hold as a tick count (ours.mjs).
// Binary format: u32 magic 'BH2I', u32 n_ticks, u32 n_pokes,
//   n_ticks * { i16 dx, i16 dy, u8 lbutton, u8 key, u16 pad } (8 bytes each),
//   n_pokes * { u32 tick, u32 addr, u32 val } (12 bytes each).
import { readFileSync, writeFileSync } from 'node:fs';

export const KEY_TO_CTL = Object.freeze({
  ' ': 'next_weapon',
  g: 'pistol', G: 'pistol',
  m: 'missile', M: 'missile',
  f: 'flare', F: 'flare',
  b: 'bomber', B: 'bomber',
  s: 'sound_toggle', S: 'sound_toggle',
  p: 'pause', P: 'pause',
  '=': 'clear_enemy',
  '1': 'cheat_ammo',
  '2': 'cheat_shield',
});

// Map 0-based BH2I events onto ctl-client 0-based pre-step ticks (matching ours.mjs and probe.c).
// sound.mjs passes tickOffset: -1 to align probe.c sound.bin ticks with ctl.c post-step g->tick event timestamps.
export function compileInputSchedule(ticks, inputSpec, { tickOffset = 0 } = {}) {
  const fireTicks = new Set();
  const aimAtTick = new Map();
  const keysAtTick = new Map();
  for (const ev of inputSpec?.events ?? []) {
    const start = ev.tick | 0, dur = ev.duration ?? 1;
    for (let t = start; t < start + dur && t < ticks; t++) {
      if (t < 0) continue;
      const gt = Math.max(0, t + tickOffset);
      if (ev.lbutton) fireTicks.add(gt);
      if (ev.dx !== undefined || ev.dy !== undefined) aimAtTick.set(gt, { dx: ev.dx ?? 0, dy: ev.dy ?? 0 });
    }
    if (ev.key !== undefined) {
      const kName = KEY_TO_CTL[typeof ev.key === 'number' ? String.fromCharCode(ev.key) : ev.key];
      if (kName && start >= 0 && start < ticks) {
        const kt = Math.max(0, start + tickOffset);
        if (!keysAtTick.has(kt)) keysAtTick.set(kt, []);
        keysAtTick.get(kt).push(kName);
      }
    }
  }
  return { fireTicks, aimAtTick, keysAtTick };
}

export function buildInputBin(spec) {
  const nTicks = spec.ticks | 0;
  const pokes = spec.pokes ?? [];
  const ticks = Array.from({ length: nTicks }, () => ({ dx: 0, dy: 0, lbutton: 0, key: 0, flags: 0 }));
  for (const ev of spec.events ?? []) {
    const start = ev.tick | 0;
    const dur = ev.duration ?? 1;
    for (let t = start; t < start + dur && t < nTicks; t++) {
      if (ev.dx !== undefined) ticks[t].dx = ev.dx | 0;
      if (ev.dy !== undefined) ticks[t].dy = ev.dy | 0;
      if (ev.lbutton !== undefined) ticks[t].lbutton = ev.lbutton ? 1 : 0;
      if (ev.key !== undefined && t === start) ticks[t].key = typeof ev.key === 'string' ? ev.key.charCodeAt(0) : (ev.key & 0xff);
      if (ev.hold !== undefined && t === start) ticks[t].flags = 1;   // probe.c INPUT_HOLD: wall-clock pause hold after this key
    }
  }
  const buf = Buffer.alloc(12 + nTicks * 8 + pokes.length * 12);
  buf.write('BH2I', 0, 4, 'ascii');
  buf.writeUInt32LE(nTicks, 4);
  buf.writeUInt32LE(pokes.length, 8);
  let off = 12;
  for (const t of ticks) {
    buf.writeInt16LE(t.dx, off);
    buf.writeInt16LE(t.dy, off + 2);
    buf.writeUInt8(t.lbutton, off + 4);
    buf.writeUInt8(t.key, off + 5);
    buf.writeUInt8(t.flags, off + 6);
    buf.writeUInt8(0, off + 7);
    off += 8;
  }
  for (const p of pokes) {
    const addr = typeof p.addr === 'string' ? Number(p.addr) : p.addr;
    const val = typeof p.val === 'string' ? Number(p.val) : p.val;
    buf.writeUInt32LE(p.tick >>> 0, off);
    buf.writeUInt32LE(addr >>> 0, off + 4);
    buf.writeUInt32LE(val >>> 0, off + 8);
    off += 12;
  }
  return buf;
}

if (import.meta.url === `file://${process.argv[1]}`) {
  const [inPath, outPath] = process.argv.slice(2);
  if (!inPath || !outPath) {
    console.error('usage: node tools/trace/input.mjs <in.json> <out.bin>');
    process.exit(2);
  }
  const spec = JSON.parse(readFileSync(inPath, 'utf8'));
  const bin = buildInputBin(spec);
  writeFileSync(outPath, bin);
  console.log(`wrote ${outPath} (${bin.length} bytes, ${spec.ticks} ticks, ${(spec.pokes ?? []).length} pokes)`);
}
