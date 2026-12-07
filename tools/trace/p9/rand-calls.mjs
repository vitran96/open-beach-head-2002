#!/usr/bin/env node
// Per-tick rand() caller EIPs (return addresses) from a v2 trace, for the L82/L88 spawn-offset analysis.
//   node tools/trace/p9/rand-calls.mjs <ticks.bin> [--from T] [--to T] [--first N] [--names]
// --from/--to keep stored tick numbers in [T1, T2] (inclusive). Without them the first N ticks (default 20) print.
// --names adds the spec/re/exe-names.tsv name of each caller. Calls beyond the 128 stored slots are counted but not listed.
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { parseTrace, tickCallers } from '../decode.mjs';
import { nameOf, parseNames } from '../names.mjs';
import { TRACE_HEADER_SIZE } from '../layout.mjs';

// rows { tick, count, callers } for the selected ticks; v1 traces have no caller block and throw
export function randCallRows(buf, { from, to, first = 20 } = {}) {
  const { tickCount, recordSize, version } = parseTrace(buf);
  if (version < 2) throw new Error('trace version 1 has no rand callers');
  const rows = [];
  for (let i = 0; i < tickCount; i++) {
    const tick = buf.readUInt32LE(TRACE_HEADER_SIZE + i * recordSize);
    if (from === undefined && to === undefined ? i >= first : (from !== undefined && tick < from) || (to !== undefined && tick > to)) continue;
    const c = tickCallers(buf, i);
    rows.push({ tick, count: c.count, callers: c.addrs });
  }
  return rows;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const args = process.argv.slice(2);
  if (args.includes('--help') || args.length === 0) {
    console.log('usage: node tools/trace/p9/rand-calls.mjs <ticks.bin> [--from T] [--to T] [--first N] [--names]');
    process.exit(args.length === 0 ? 2 : 0);
  }
  const opt = (n) => { const i = args.indexOf(`--${n}`); return i < 0 ? undefined : Number(args[i + 1]); };
  const from = opt('from'), to = opt('to'), first = opt('first') ?? 20;
  try {
    const buf = readFileSync(args[0]);
    const names = args.includes('--names') ? parseNames(readFileSync(new URL('../../../spec/re/exe-names.tsv', import.meta.url), 'utf8')) : undefined;   // parse once, not per address
    for (const r of randCallRows(buf, { from, to, first })) {
      const list = r.callers.map((a) => `0x${a.toString(16)}${args.includes('--names') ? ` ${nameOf(a, names) ?? '(no name)'}` : ''}`);
      const more = r.count > r.callers.length ? ` (+${r.count - r.callers.length} not stored)` : '';
      console.log(`tick ${r.tick} calls ${r.count}: ${list.join(' ') || '-'}${more}`);
    }
  } catch (e) { console.error(e.message); process.exit(2); }
}
