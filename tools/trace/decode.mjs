#!/usr/bin/env node
// Reads a per-tick trace (ticks.bin) and prints named entity and state fields of slots.
// Usage: node tools/trace/decode.mjs FILE --tick N (--slot S | --kind K)
//        node tools/trace/decode.mjs --selftest
// --tick N matches the stored u32 tick number. S accepts 37 or 0x25. K is a kind key from layout.mjs.
// Trace format (written by tools/bh2-probe/probe.c): 28-byte header 'BH2T', u32 version (1 or 2), entity stride, entity count, state stride, state count, rand seed; then per tick
// u32 tick, u32 rand_state, 650 entity records (132 bytes), 650 state records (124 bytes); v2 adds the rand-caller block (layout.mjs).

import { openSync, readSync, fstatSync, closeSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';
import {
  ENTITY_COUNT, ENTITY_STRIDE, STATE_COUNT, STATE_STRIDE, TRACE_MAGIC, TRACE_VERSION, TRACE_VERSIONS,
  TRACE_HEADER_SIZE, TICK_PREFIX_SIZE, TICK_RECORD_SIZE, RAND_CALLER_SLOTS, tickRecordSize, ENTITY_FIELDS, STATE_FIELDS,
  SLOT_RANGES, kindOf, slotsOfKind,
} from './layout.mjs';

const hex = (n) => `0x${n.toString(16)}`;

// Checks the header against the layout and the file size (size: the whole file when buf holds only the header).
export function parseTrace(buf, size = buf.length) {
  if (buf.length < TRACE_HEADER_SIZE) throw new Error(`trace shorter than its ${TRACE_HEADER_SIZE}-byte header`);
  const magic = buf.toString('latin1', 0, 4);
  if (magic !== TRACE_MAGIC) throw new Error(`bad magic ${JSON.stringify(magic)}`);
  const version = buf.readUInt32LE(4);
  if (!TRACE_VERSIONS.includes(version)) throw new Error(`unsupported trace version ${version}`);
  const got = [8, 12, 16, 20].map((o) => buf.readUInt32LE(o)), want = [ENTITY_STRIDE, ENTITY_COUNT, STATE_STRIDE, STATE_COUNT];
  if (got.some((v, i) => v !== want[i])) throw new Error(`table layout ${got} differs from ${want}`);
  const rs = tickRecordSize(version), body = size - TRACE_HEADER_SIZE;
  if (body < 0 || body % rs) throw new Error(`size ${size} is not a header plus whole ticks of ${rs} bytes`);
  return { version, recordSize: rs, tickCount: body / rs, seed: buf.readUInt32LE(24) };
}

// Record size of a trace buffer (read from its header version).
export const recSizeOf = (buf) => tickRecordSize(buf.readUInt32LE(4));

// Return addresses of the rand() calls that led to this tick's rng state, in call order; null for a v1 trace.
// { count: calls made, addrs: the stored ones (count may exceed RAND_CALLER_SLOTS) }
export function tickCallers(buf, recordIndex) {
  if (buf.readUInt32LE(4) < 2) return null;
  const at = TRACE_HEADER_SIZE + recordIndex * recSizeOf(buf) + TICK_RECORD_SIZE;
  const count = buf.readUInt32LE(at), addrs = [];
  for (let i = 0; i < Math.min(count, RAND_CALLER_SLOTS); i++) addrs.push(buf.readUInt32LE(at + 4 + 4 * i));
  return { count, addrs };
}

// Returns the record index of the tick with this stored tick number, or -1.
export function findTick(buf, tick) {
  const { tickCount, recordSize } = parseTrace(buf);
  for (let i = 0; i < tickCount; i++) {
    if (buf.readUInt32LE(TRACE_HEADER_SIZE + i * recordSize) === tick) return i;
  }
  return -1;
}

// Reads one named field from a record buffer at the given record base.
function readField(buf, base, f) {
  if (f.type === 'i32') return buf.readInt32LE(base + f.off);
  if (f.type === 'u32') return buf.readUInt32LE(base + f.off);
  return buf.readFloatLE(base + f.off);
}

// Decodes one slot of one tick record. Returns { tick, rand, slot, kind, entity, state }.
export function decodeSlot(buf, recordIndex, slot) {
  if (!Number.isInteger(slot) || slot < 0 || slot >= ENTITY_COUNT) throw new Error(`slot out of range: ${slot}`);
  const rec = TRACE_HEADER_SIZE + recordIndex * recSizeOf(buf);
  const entBase = rec + TICK_PREFIX_SIZE + slot * ENTITY_STRIDE;
  const stateBase = rec + TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + slot * STATE_STRIDE;
  const entity = {};
  for (const f of ENTITY_FIELDS) entity[f.name] = readField(buf, entBase, f);
  const state = {};
  for (const f of STATE_FIELDS) state[f.name] = readField(buf, stateBase, f);
  return {
    tick: buf.readUInt32LE(rec), rand: buf.readUInt32LE(rec + 4), slot, kind: kindOf(slot), entity, state,
  };
}

// Formats a decoded slot, one named field per line with its confidence.
export function formatSlot(d) {
  const out = [`tick ${d.tick} rand ${d.rand} slot ${hex(d.slot)} kind ${d.kind ?? 'none'}`];
  out.push('  entity:');
  for (const f of ENTITY_FIELDS) out.push(`    ${f.name.padEnd(12)} ${fmt(d.entity[f.name], f)}  [${f.conf}] ${f.note}`);
  out.push('  state:');
  for (const f of STATE_FIELDS) out.push(`    ${f.name.padEnd(12)} ${fmt(d.state[f.name], f)}  [${f.conf}] ${f.note}`);
  return out.join('\n');
}

function fmt(v, f) {
  return f.type === 'f32' ? v.toPrecision(7) : String(v);
}

// Resolves a slot argument: decimal or 0x hex.
function parseSlot(s) {
  const n = Number(s);
  if (!Number.isInteger(n)) throw new Error(`bad slot ${s}`);
  return n;
}

// Reads only the header and the one record of the wanted tick (a trace can be gigabytes); returns a one-record buffer.
function loadTick(file, tick) {
  const fd = openSync(file, 'r');
  try {
    const head = Buffer.alloc(TRACE_HEADER_SIZE);
    readSync(fd, head, 0, TRACE_HEADER_SIZE, 0);
    const { tickCount, recordSize } = parseTrace(head, fstatSync(fd).size);
    const four = Buffer.alloc(4);
    for (let i = 0; i < tickCount; i++) {
      const at = TRACE_HEADER_SIZE + i * recordSize;
      readSync(fd, four, 0, 4, at);
      if (four.readUInt32LE(0) !== tick) continue;
      const rec = Buffer.alloc(recordSize);
      readSync(fd, rec, 0, recordSize, at);
      return { buf: Buffer.concat([head, rec]), idx: 0 };
    }
    return { idx: -1 };
  } finally { closeSync(fd); }
}

function main(argv) {
  if (argv.includes('--selftest')) return selftest();
  const get = (flag) => {
    const i = argv.indexOf(flag);
    return i >= 0 ? argv[i + 1] : undefined;
  };
  const file = argv.find((a, i) => !a.startsWith('--') && (i === 0 || !argv[i - 1].startsWith('--')));
  const tick = get('--tick');
  const slotArg = get('--slot');
  const kind = get('--kind');
  if (!file || tick === undefined || (slotArg === undefined && kind === undefined)) {
    console.error('usage: node tools/trace/decode.mjs FILE --tick N (--slot S | --kind K)');
    return 2;
  }
  const { buf, idx } = loadTick(file, Number(tick));
  if (idx < 0) throw new Error(`tick ${tick} not in trace`);
  const slots = slotArg !== undefined ? [parseSlot(slotArg)] : slotsOfKind(kind);
  if (slots.length === 0) throw new Error(`no slots for kind ${kind} (known: ${SLOT_RANGES.map((r) => r.kind).join(', ')})`);
  for (const s of slots) console.log(formatSlot(decodeSlot(buf, idx, s)));
  return 0;
}

function selftest() {
  // Synthetic trace: two ticks, tank slot 0x25 active on tick 5 and inactive on tick 6.
  const tickCount = 2;
  const buf = Buffer.alloc(TRACE_HEADER_SIZE + tickCount * TICK_RECORD_SIZE);
  buf.write(TRACE_MAGIC, 0, 'latin1');
  buf.writeUInt32LE(1, 4);   // a v1 trace; v2 is covered in trace.test.mjs
  [ENTITY_STRIDE, ENTITY_COUNT, STATE_STRIDE, 650, 640].forEach((v, i) => buf.writeUInt32LE(v, 8 + i * 4));
  const slot = 0x25;
  const ent = (r) => TRACE_HEADER_SIZE + r * TICK_RECORD_SIZE + TICK_PREFIX_SIZE + slot * ENTITY_STRIDE;
  const st = (r) => TRACE_HEADER_SIZE + r * TICK_RECORD_SIZE + TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + slot * STATE_STRIDE;
  for (let r = 0; r < tickCount; r++) {
    buf.writeUInt32LE(5 + r, TRACE_HEADER_SIZE + r * TICK_RECORD_SIZE);
    buf.writeUInt32LE(1000 + r, TRACE_HEADER_SIZE + r * TICK_RECORD_SIZE + 4);
  }
  buf.writeInt32LE(1, ent(0));           // active
  buf.writeInt32LE(-1, ent(0) + 0x0c);   // parent none
  buf.writeFloatLE(1.5, ent(0) + 0x5c);  // pos_x
  buf.writeUInt32LE(0x3, ent(0) + 0x80); // light mask
  buf.writeInt32LE(3, st(0));            // state
  buf.writeInt32LE(9, st(0) + 0x74);     // delay
  buf.writeInt32LE(0, ent(1));           // inactive on tick 6

  assert.equal(ENTITY_STRIDE, 132);
  assert.equal(STATE_STRIDE, 124);
  assert.equal(TICK_RECORD_SIZE, 8 + 650 * 132 + 650 * 124);
  assert.equal(findTick(buf, 5), 0);
  assert.equal(findTick(buf, 6), 1);
  assert.equal(findTick(buf, 7), -1);
  const a = decodeSlot(buf, 0, slot);
  assert.equal(a.kind, 'tank');
  assert.equal(a.entity.active, 1);
  assert.equal(a.entity.parent, -1);
  assert.equal(a.entity.pos_x, 1.5);
  assert.equal(a.entity.light_mask, 3);
  assert.equal(a.state.state, 3);
  assert.equal(a.state.delay, 9);
  assert.equal(decodeSlot(buf, 1, slot).entity.active, 0);
  assert.equal(kindOf(0x31), 'tank_turret');
  assert.equal(kindOf(0x84), 'jet');
  assert.equal(kindOf(0x61), null);
  assert.equal(parseTrace(buf).tickCount, 2); assert.equal(parseTrace(buf).seed, 640);
  assert.throws(() => parseTrace(buf.subarray(0, buf.length - 1)), /whole ticks/);
  assert.throws(() => parseTrace(Buffer.from('NOPE' + '\0'.repeat(24))), /bad magic/);
  console.log('trace decode selftest: ok');
  return 0;
}

if (process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1]) {
  try {
    process.exitCode = main(process.argv.slice(2));
  } catch (err) {
    console.error(`decode: ${err.message}`);
    process.exitCode = 1;
  }
}
