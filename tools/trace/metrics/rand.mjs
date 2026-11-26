#!/usr/bin/env node
// Count 32-bit MSVCRT LCG rand() steps between consecutive rng values (FT-30).
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { TRACE_HEADER_SIZE } from '../layout.mjs';
import { parseTrace, tickCallers } from '../decode.mjs';

export function lcgSteps(prev, next, max = 5000) {
  let x = prev >>> 0;
  const target = next >>> 0;
  if (x === target) return 0;
  for (let i = 1; i <= max; i++) {
    x = (Math.imul(x, 214013) + 2531011) >>> 0;
    if (x === target) return i;
  }
  return -1;
}

// callers[i] = { count, addrs } from a v2 trace (decode.mjs tickCallers) or null/undefined (v1, our side).
// Row: caller = first return address of the tick (null without a v2 list), callers = all stored ones in call order, callerCount = calls the probe saw.
export function randPerTick(rngs, callers = []) {
  return rngs.map((rng, i) => ({
    tick: i,
    rng: rng >>> 0,
    calls: i === 0 ? 0 : lcgSteps(rngs[i - 1], rng),
    caller: callers[i]?.addrs[0] ?? null,
    callers: callers[i]?.addrs ?? null,
    callerCount: callers[i]?.count ?? null,
  }));
}

export function traceRandSeries(ticksBinPath) {
  const buf = Buffer.isBuffer(ticksBinPath) ? ticksBinPath : readFileSync(ticksBinPath);
  const { tickCount, recordSize } = parseTrace(buf);
  const rngs = [], callers = [];
  for (let i = 0; i < tickCount; i++) {
    rngs.push(buf.readUInt32LE(TRACE_HEADER_SIZE + i * recordSize + 4));
    callers.push(tickCallers(buf, i));
  }
  return randPerTick(rngs, callers);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const file = process.argv[2];
  if (!file) { console.error('usage: node tools/trace/metrics/rand.mjs <ticks.bin>'); process.exit(2); }
  const rows = traceRandSeries(file);
  const total = rows.reduce((a, r) => a + (r.calls > 0 ? r.calls : 0), 0);
  console.log(`ticks=${rows.length} total_rand_calls=${total}`);
  for (const r of rows.slice(0, 20)) console.log(`  t=${r.tick} rng=0x${r.rng.toString(16).padStart(8, '0')} calls=${r.calls}`);
}
