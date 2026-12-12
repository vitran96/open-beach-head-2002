// node --test tools/trace/diff.test.mjs   (LVL-23 c130-alt crate drop & far lane position checks in diffProperties)
import test from 'node:test';
import assert from 'node:assert/strict';
import { diffProperties, worldPos } from './diff.mjs';
import { decodeSlot } from './decode.mjs';
import {
  TRACE_MAGIC, TRACE_VERSION, TRACE_HEADER_SIZE, TICK_PREFIX_SIZE,
  ENTITY_COUNT, ENTITY_STRIDE, STATE_COUNT, STATE_STRIDE, ENTITY_FIELDS, STATE_FIELDS, slotsOfKind, tickRecordSize,
} from './layout.mjs';

const off = (fields, name) => fields.find((f) => f.name === name).off;
const REC_SIZE = tickRecordSize(TRACE_VERSION);

function makeOrig(ticks) {
  const buf = Buffer.alloc(TRACE_HEADER_SIZE + ticks.length * REC_SIZE);
  buf.write(TRACE_MAGIC, 0, 'ascii');
  buf.writeUInt32LE(TRACE_VERSION, 4);
  buf.writeUInt32LE(ENTITY_STRIDE, 8);
  buf.writeUInt32LE(ENTITY_COUNT, 12);
  buf.writeUInt32LE(STATE_STRIDE, 16);
  buf.writeUInt32LE(STATE_COUNT, 20);
  for (let t = 0; t < ticks.length; t++) {
    const rec = TRACE_HEADER_SIZE + t * REC_SIZE;
    buf.writeUInt32LE(t, rec);
    buf.writeUInt32LE(1, rec + 4);
    for (const u of ticks[t]) {
      const eb = rec + TICK_PREFIX_SIZE + u.slot * ENTITY_STRIDE;
      buf.writeInt32LE(1, eb + off(ENTITY_FIELDS, 'active'));
      buf.writeInt32LE(u.parent ?? -1, eb + off(ENTITY_FIELDS, 'parent'));
      buf.writeFloatLE(u.pos[0], eb + off(ENTITY_FIELDS, 'pos_x'));
      buf.writeFloatLE(u.pos[1], eb + off(ENTITY_FIELDS, 'pos_y'));
      buf.writeFloatLE(u.pos[2], eb + off(ENTITY_FIELDS, 'pos_z'));
      buf.writeFloatLE(u.yaw ?? 0, eb + off(ENTITY_FIELDS, 'yaw_deg'));
      if (u.carrier) {
        buf.writeFloatLE(u.pitch ?? 0, eb + off(ENTITY_FIELDS, 'pitch_deg'));
        buf.writeFloatLE(u.yaw ?? 0, eb + off(ENTITY_FIELDS, 'yaw_deg'));
        buf.writeFloatLE(u.roll ?? 0, eb + off(ENTITY_FIELDS, 'roll_deg'));
        buf.writeFloatLE(u.m?.[0] ?? 1, eb + off(ENTITY_FIELDS, 'm00'));
        buf.writeFloatLE(u.m?.[1] ?? 0, eb + off(ENTITY_FIELDS, 'm01'));
        buf.writeFloatLE(u.m?.[4] ?? 1, eb + off(ENTITY_FIELDS, 'm11'));
        buf.writeFloatLE(u.m?.[7] ?? 0, eb + off(ENTITY_FIELDS, 'm21'));
        buf.writeFloatLE(u.m?.[8] ?? 1, eb + off(ENTITY_FIELDS, 'm22'));
      }
      const sb = rec + TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + u.slot * STATE_STRIDE;
      buf.writeInt32LE(u.state ?? 1, sb + off(STATE_FIELDS, 'state'));
    }
  }
  return buf;
}

test('diffProperties checks c130-alt crate drop positions (parented prize slots) and far c130 spawn position', () => {
  const [c0, c1] = slotsOfKind('c130');
  const car = 0x126;
  const crateSlot = slotsOfKind('prize')[0];
  const orig = makeOrig([
    [{ slot: c1, pos: [4500, 4000, -32000], yaw: 180, state: 1 }],
    [{ slot: c1, pos: [4500, 4000, -31860], yaw: 180, state: 2 }, { slot: c0, pos: [200, 4100, -33000], yaw: 0, state: 1 }],
    [
      { slot: c1, pos: [4500, 4000, -31720], yaw: 180, state: 2 },
      { slot: c0, pos: [200, 4100, -32860], yaw: 0, state: 2 },
      { slot: car, pos: [200, 4100, -32860], yaw: 0, carrier: true },
      { slot: crateSlot, parent: car, pos: [0, -250, 0], yaw: 99, state: 1 },
    ],
  ]);

  const mkOurs = (mut = () => {}) => {
    const trace = [
      { tick: 0, rng: 1, entities: [{ slot: c1, kind: 'c130', active: true, state: 1, pos: [4500, 4000, -32000], yaw: 180 }] },
      { tick: 1, rng: 1, entities: [{ slot: c1, kind: 'c130', active: true, state: 2, pos: [4500, 4000, -31860], yaw: 180 }, { slot: c0, kind: 'c130', active: true, state: 1, pos: [200, 4100, -33000], yaw: 0 }] },
      { tick: 2, rng: 1, entities: [
        { slot: c1, kind: 'c130', active: true, state: 2, pos: [4500, 4000, -31720], yaw: 180 },
        { slot: c0, kind: 'c130', active: true, state: 2, pos: [200, 4100, -32860], yaw: 0 },
        { slot: 0, kind: 'crate', active: true, state: 1, pos: [200, 3850, -32860], yaw: 0 },
      ] },
    ];
    mut(trace);
    return { trace };
  };

  assert.equal(diffProperties(orig, mkOurs()).ok, true);

  // Mutation 1: crate drop shifted (e.g. wrong lane / far mismatch) -> FAIL
  const badDrop = diffProperties(orig, mkOurs((tr) => { tr[2].entities[2].pos[0] += 20; }));
  assert.equal(badDrop.ok, false);
  assert.match(badDrop.diffs[0], /crate#0 spawn position/);

  // Mutation 2: far c130 missing 4096 lateral shift -> FAIL
  const badFar = diffProperties(orig, mkOurs((tr) => { tr[0].entities[0].pos[0] -= 4096; }));
  assert.equal(badFar.ok, false);
  assert.match(badFar.diffs[0], /c130#0 spawn position/);

  // Mutation 3: missing crate drop -> FAIL
  const badCount = diffProperties(orig, mkOurs((tr) => { tr[2].entities.pop(); }));
  assert.equal(badCount.ok, false);
  assert.match(badCount.diffs[0], /crate count: orig 1, ours 0/);
});

test('worldPos reconstructs carrier orientation from pitch/yaw/roll and ignores shake in m00..m22', () => {
  const car = 0x131, sol = slotsOfKind('infantry')[0];
  const pitch = -30.26, yaw = 127.97;
  // Perturb m01/m11/m21 with camera shake as BH2.exe 0x403d8c does; worldPos must ignore m00..m22.
  const buf = makeOrig([[
    { slot: car, pos: [1000, 2000, -3000], pitch, yaw, roll: 0, carrier: true, m: [1, 0.5, 0, 0, 0.2, 0, 0, -0.4, 1] },
    { slot: sol, parent: car, pos: [0, -300, 0], state: 1 },
  ]]);
  const w = worldPos(buf, 0, decodeSlot(buf, 0, sol));
  const p = pitch * Math.PI / 180, y = yaw * Math.PI / 180;
  const want = [1000 + 300 * Math.sin(p) * Math.sin(y), 2000 - 300 * Math.cos(p), -3000 + 300 * Math.sin(p) * Math.cos(y)];
  want.forEach((v, i) => assert.ok(Math.abs(w.pos[i] - v) < 1e-3, `axis ${i}: ${w.pos[i]} vs ${v}`));
});
