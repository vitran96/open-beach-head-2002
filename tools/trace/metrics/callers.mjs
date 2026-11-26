#!/usr/bin/env node
// rand() callers in a v2 trace (T1-b).
//   node tools/trace/metrics/callers.mjs <ticks.bin>             calls per caller, named from spec/re/exe-names.tsv
//   node tools/trace/metrics/callers.mjs --same <v1.bin> <v2.bin> do both traces hold the same game state on every tick? (proof the hook changes nothing)
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { parseTrace, tickCallers } from '../decode.mjs';
import { traceRandSeries } from './rand.mjs';
import { TRACE_HEADER_SIZE, TICK_RECORD_SIZE } from '../layout.mjs';
import { nameOf } from '../names.mjs';

// { calls: total rand calls seen, byCaller: Map addr -> count, ticks, truncated: ticks with more calls than stored addresses,
//   countMismatch: ticks (from 1) where the hook's call count differs from the rng's lcg step count: the hook missed or invented a call }
export function callerSummary(buf) {
  const { tickCount, version } = parseTrace(buf);
  if (version < 2) throw new Error('trace version 1 has no rand callers');
  const byCaller = new Map();
  let calls = 0, truncated = 0, countMismatch = 0;
  const steps = traceRandSeries(buf);
  for (let t = 0; t < tickCount; t++) {
    const c = tickCallers(buf, t);
    if (t > 0 && c.count !== steps[t].calls) countMismatch++;
    calls += c.count;
    if (c.count > c.addrs.length) truncated++;
    for (const a of c.addrs) byCaller.set(a, (byCaller.get(a) ?? 0) + 1);
  }
  return { calls, byCaller, ticks: tickCount, truncated, countMismatch };
}

// First tick whose game-state bytes (tick number, rng, all entity and state records) differ between a v1 and a v2 trace, or -1; ticks beyond the shorter trace are not compared.
export function firstStateDiff(v1, v2) {
  const a = parseTrace(v1), b = parseTrace(v2);
  const n = Math.min(a.tickCount, b.tickCount);
  for (let t = 0; t < n; t++) {
    const x = TRACE_HEADER_SIZE + t * a.recordSize, y = TRACE_HEADER_SIZE + t * b.recordSize;
    if (v1.compare(v2, y, y + TICK_RECORD_SIZE, x, x + TICK_RECORD_SIZE) !== 0) return t;
  }
  return -1;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const args = process.argv.slice(2);
  if (args[0] === '--same' && args.length === 3) {
    const [x, y] = args.slice(1).map((f) => readFileSync(f));
    const d = firstStateDiff(x, y);
    console.log(d < 0 ? `identical game state on all ${Math.min(parseTrace(x).tickCount, parseTrace(y).tickCount)} ticks` : `first state difference at tick ${d}`);
    process.exit(d < 0 ? 0 : 1);
  } else if (args.length === 1) {
    const s = callerSummary(readFileSync(args[0]));
    console.log(`ticks ${s.ticks}, rand calls ${s.calls}, ticks with a cut list ${s.truncated}, ticks where the hook count != lcg steps ${s.countMismatch}`);
    for (const [a, n] of [...s.byCaller].sort((p, q) => q[1] - p[1])) console.log(`  0x${a.toString(16)}  ${nameOf(a) ?? '(no name)'}  x${n}`);
  } else { console.error('usage: callers.mjs <ticks.bin> | --same <v1.bin> <v2.bin>'); process.exit(2); }
}
