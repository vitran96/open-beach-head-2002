#!/usr/bin/env node
// Count 32-bit MSVCRT LCG rand() steps between consecutive rng values (FT-30).
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { TRACE_HEADER_SIZE, TICK_RECORD_SIZE } from '../layout.mjs';
import { parseTrace } from '../decode.mjs';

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

export function randPerTick(rngs) {
  return rngs.map((rng, i) => ({
    tick: i,
    rng: rng >>> 0,
    calls: i === 0 ? 0 : lcgSteps(rngs[i - 1], rng),
  }));
}

export function traceRandSeries(ticksBinPath) {
  const buf = readFileSync(ticksBinPath);
  const { tickCount } = parseTrace(buf);
  const rngs = [];
  for (let i = 0; i < tickCount; i++) {
    rngs.push(buf.readUInt32LE(TRACE_HEADER_SIZE + i * TICK_RECORD_SIZE + 4));
  }
  return randPerTick(rngs);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const file = process.argv[2];
  if (!file) { console.error('usage: node tools/trace/metrics/rand.mjs <ticks.bin>'); process.exit(2); }
  const rows = traceRandSeries(file);
  const total = rows.reduce((a, r) => a + (r.calls > 0 ? r.calls : 0), 0);
  console.log(`ticks=${rows.length} total_rand_calls=${total}`);
  for (const r of rows.slice(0, 20)) console.log(`  t=${r.tick} rng=0x${r.rng.toString(16).padStart(8, '0')} calls=${r.calls}`);
}
