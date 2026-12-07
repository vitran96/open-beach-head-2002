// node --test tools/trace/p9/rand-calls.test.mjs   (caller EIPs per tick on a synthetic v2 trace; v1 must throw)
import test from 'node:test';
import assert from 'node:assert/strict';
import { randCallRows } from './rand-calls.mjs';
import { TRACE_MAGIC, TRACE_HEADER_SIZE, tickRecordSize, TICK_RECORD_SIZE } from '../layout.mjs';

// header + 4 ticks; tick t holds callers[t] in its caller block (count = list length)
function synth(version, callers) {
  const rs = tickRecordSize(version);
  const buf = Buffer.alloc(TRACE_HEADER_SIZE + callers.length * rs);
  buf.write(TRACE_MAGIC, 0, 'latin1'); buf.writeUInt32LE(version, 4);
  [132, 650, 124, 650].forEach((v, i) => buf.writeUInt32LE(v, 8 + i * 4));
  callers.forEach((c, t) => {
    const rec = TRACE_HEADER_SIZE + t * rs;
    buf.writeUInt32LE(100 + t, rec);
    if (version < 2) return;
    buf.writeUInt32LE(c.length, rec + TICK_RECORD_SIZE);
    c.forEach((a, i) => buf.writeUInt32LE(a, rec + TICK_RECORD_SIZE + 4 + 4 * i));
  });
  return buf;
}

test('randCallRows picks ticks by range or first N and lists caller EIPs; v1 throws', () => {
  const buf = synth(2, [[], [0x40acfe], [0x430260, 0x40ad10], [0x40acfe]]);
  assert.deepEqual(randCallRows(buf, { from: 101, to: 102 }), [
    { tick: 101, count: 1, callers: [0x40acfe] },
    { tick: 102, count: 2, callers: [0x430260, 0x40ad10] },
  ]);
  assert.deepEqual(randCallRows(buf, { first: 2 }).map((r) => r.tick), [100, 101]);
  assert.throws(() => randCallRows(synth(1, [[]])), /version 1/);
});
