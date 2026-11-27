import test from 'node:test';
import assert from 'node:assert/strict';
import { diffProperties } from './diff.mjs';
import { TRACE_HEADER_SIZE, TICK_PREFIX_SIZE, ENTITY_COUNT, ENTITY_STRIDE, ENTITY_FIELDS, STATE_FIELDS, TRACE_MAGIC, tickRecordSize, slotsOfKind } from './layout.mjs';
import { DEFAULT_LEVELS, DEFAULT_SEEDS, DEFAULT_TICKS, formatLevelsReport, parseArgs, summarizeLevel } from './levels.mjs';

const off = (name) => ENTITY_FIELDS.find((f) => f.name === name).off;
const stOff = STATE_FIELDS.find((f) => f.name === 'state').off;

function makeSyntheticOrig(ticks, entries, spotlight = false) {
  const rs = tickRecordSize(2);
  const buf = Buffer.alloc(TRACE_HEADER_SIZE + ticks * rs);
  buf.write(TRACE_MAGIC, 0, 'latin1'); buf.writeUInt32LE(2, 4);
  [ENTITY_STRIDE, ENTITY_COUNT, 124, 650, 1].forEach((v, i) => buf.writeUInt32LE(v, 8 + i * 4));
  for (let t = 0; t < ticks; t++) {
    const rec = TRACE_HEADER_SIZE + t * rs;
    buf.writeUInt32LE(t, rec); buf.writeUInt32LE(1, rec + 4);
    for (let s = 0; s < ENTITY_COUNT; s++) buf.writeInt32LE(-1, rec + TICK_PREFIX_SIZE + s * ENTITY_STRIDE + off('parent')); // L41: explicit -1
    if (spotlight) buf.writeInt32LE(1, rec + TICK_PREFIX_SIZE + 1 * ENTITY_STRIDE);
    for (const [slot, st] of entries[t] ?? []) {
      buf.writeInt32LE(1, rec + TICK_PREFIX_SIZE + slot * ENTITY_STRIDE);
      buf.writeInt32LE(st, rec + TICK_PREFIX_SIZE + ENTITY_COUNT * ENTITY_STRIDE + slot * 124 + stOff);
    }
  }
  return buf;
}

test('parseArgs handles defaults, --all, --levels, --seeds, --ticks, --out', () => {
  const def = parseArgs([]);
  assert.deepEqual(def.levels, DEFAULT_LEVELS);
  assert.deepEqual(def.seeds, DEFAULT_SEEDS);
  assert.equal(def.ticks, DEFAULT_TICKS);
  assert.equal(new Set(DEFAULT_LEVELS).size, DEFAULT_LEVELS.length);

  const all = parseArgs(['--all', '--seeds', '0,1', '--ticks', '500', '--out', 'out/x.md']);
  assert.equal(all.levels.length, 99);
  assert.equal(all.levels[0], 1);
  assert.equal(all.levels[98], 99);
  assert.deepEqual(all.seeds, [0, 1]);
  assert.equal(all.ticks, 500);
  assert.equal(all.out, 'out/x.md');

  const custom = parseArgs(['--levels', '1, 22, 24']);
  assert.deepEqual(custom.levels, [1, 22, 24]);

  assert.throws(() => parseArgs(['--levels', '100']), /invalid levels/);
  assert.throws(() => parseArgs(['--ticks', '1']), /invalid ticks/);
});

test('summarizeLevel and formatLevelsReport on matching and mismatching synthetic traces', () => {
  const tankSlot = slotsOfKind('tank')[0];
  const sSlot0 = slotsOfKind('infantry')[0];
  const sSlot1 = slotsOfKind('infantry')[1];
  const orig = makeSyntheticOrig(4, [
    [[tankSlot, 1]],
    [[tankSlot, 3], [sSlot0, 9], [sSlot1, 9]],
    [[tankSlot, 3], [sSlot0, 0x13], [sSlot1, 0x13]],
    [[tankSlot, 7], [sSlot0, 0x13], [sSlot1, 0x13]],
  ], true);

  const mkOurs = (mut = () => {}) => {
    const trace = [
      { tick: 0, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 1, parent: -1 }] },
      { tick: 1, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 3, parent: -1 }, { slot: sSlot0, kind: 'soldier', active: true, state: 9, parent: -1 }, { slot: sSlot1, kind: 'soldier', active: true, state: 9, parent: -1 }] },
      { tick: 2, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 3, parent: -1 }, { slot: sSlot0, kind: 'soldier', active: true, state: 2, parent: -1 }, { slot: sSlot1, kind: 'soldier', active: true, state: 2, parent: -1 }] },
      { tick: 3, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 7, parent: -1 }, { slot: sSlot0, kind: 'soldier', active: true, state: 2, parent: -1 }, { slot: sSlot1, kind: 'soldier', active: true, state: 2, parent: -1 }] },
    ];
    const header = { t1: { spotlight: true, enemy_total: 10 } };
    mut(trace, header);
    return { header, trace };
  };

  const okRow = summarizeLevel(22, [
    { seed: 1, enemyTotal: 10, diff: diffProperties(orig, mkOurs()) },
    { seed: 2, enemyTotal: 10, diff: diffProperties(orig, mkOurs()) },
  ]);
  assert.equal(okRow.ok, true);
  assert.equal(okRow.enemy, '10');
  assert.equal(okRow.spotlight, 'true (match)');
  assert.equal(okRow.counts, 'tank 1/1; soldier 2/2');
  assert.equal(okRow.spawns, 'match (tank 0; soldier 1x2)');
  assert.equal(okRow.states, 'match');

  const badRow = summarizeLevel(24, [
    { seed: 1, enemyTotal: 96, diff: diffProperties(orig, mkOurs()) },
    {
      seed: 2,
      enemyTotal: 96,
      diff: diffProperties(orig, mkOurs((tr, h) => {
        h.t1.spotlight = false;
        tr[1].entities = tr[1].entities.filter((e) => e.slot !== sSlot1);
        tr[3].entities[0].state = 6;
      })),
    },
    {
      seed: 3,
      enemyTotal: 96,
      diff: diffProperties(orig, mkOurs((tr) => {
        for (const tick of tr) tick.entities = tick.entities.filter((e) => e.slot !== sSlot1);
      })),
    },
  ]);
  assert.equal(badRow.ok, false);
  assert.match(badRow.spotlight, /DIFF s2: orig true, ours false/);
  assert.match(badRow.counts, /soldier s1:2\/2 s2:2\/2 s3:2\/1/);
  assert.match(badRow.spawns, /DIFF: s2 soldier#1 1 vs 2/);
  assert.match(badRow.states, /^s2: tank#0 state ours G_WANDER \(orig 7\)/);

  const md = formatLevelsReport([okRow, badRow], { ticks: 4, seeds: [1, 2] });
  assert.match(md, /\| Level \| Seeds \| Ticks \| ENEMY \(t1\) \| Spotlight \| Counts \(orig\/ours\) \| Spawn ticks \| Mapped state sequence \|/);
  assert.match(md, /\| 22 \| 1,2 \| 4 \| 10 \| true \(match\) \| tank 1\/1; soldier 2\/2 \| match \(tank 0; soldier 1x2\) \| match \|/);
  assert.match(md, /\| 24 \| 1,2,3 \| 4 \| 96 \|/);
});
