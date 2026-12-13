import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdtempSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { diffProperties } from './diff.mjs';
import { TRACE_HEADER_SIZE, TICK_PREFIX_SIZE, ENTITY_COUNT, ENTITY_STRIDE, ENTITY_FIELDS, STATE_FIELDS, TRACE_MAGIC, tickRecordSize, slotsOfKind } from './layout.mjs';
import { DEFAULT_LEVELS, DEFAULT_SEEDS, DEFAULT_TICKS, DIFF_ALLOWLIST, checkAllowlist, formatLevelsReport, parseArgs, runLevelBatch, summarizeLevel } from './levels.mjs';
import { parseArgs as parseProbeArgs, slotPaths } from '../bh2-probe/run.mjs';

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

  const custom = parseArgs(['--levels', '1, 22, 24', '--jobs', '3']);
  assert.deepEqual(custom.levels, [1, 22, 24]);
  assert.equal(custom.jobs, 3);
  assert.equal(def.jobs, 1);

  assert.throws(() => parseArgs(['--levels', '100']), /invalid levels/);
  assert.throws(() => parseArgs(['--ticks', '1']), /invalid ticks/);
  assert.throws(() => parseArgs(['--jobs', '0']), /invalid jobs/);
  assert.throws(() => parseArgs(['--jobs', 'abc']), /invalid jobs/);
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
      { tick: 0, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 1, parent: -1, pos: [0, 0, 0], yaw: 0 }] },
      { tick: 1, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 3, parent: -1 }, { slot: sSlot0, kind: 'soldier', active: true, state: 9, parent: -1 }, { slot: sSlot1, kind: 'soldier', active: true, state: 9, parent: -1 }] },
      { tick: 2, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 3, parent: -1 }, { slot: sSlot0, kind: 'soldier', active: true, state: 2, parent: -1 }, { slot: sSlot1, kind: 'soldier', active: true, state: 2, parent: -1 }] },
      { tick: 3, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 7, parent: -1 }, { slot: sSlot0, kind: 'soldier', active: true, state: 2, parent: -1 }, { slot: sSlot1, kind: 'soldier', active: true, state: 2, parent: -1 }] },
    ];
    for (const tk of trace) for (const e of tk.entities) { e.pos = [0, 0, 0]; e.yaw = 0; }   // same spawn pose as the synthetic orig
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
  assert.equal(okRow.position, 'match');
  assert.equal(okRow.heading, 'match');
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
  assert.match(md, /\| Level \| Seeds \| Ticks \| ENEMY \(t1\) \| Spotlight \| Counts \(orig\/ours\) \| Spawn ticks \| Position \(x,z\) \| Heading \| Mapped state sequence \|/);
  assert.match(md, /\| 22 \| 1,2 \| 4 \| 10 \| true \(match\) \| tank 1\/1; soldier 2\/2 \| match \(tank 0; soldier 1x2\) \| match \| match \| match \|/);
  assert.match(md, /\| 24 \| 1,2,3 \| 4 \| 96 \|/);
});

test('diffProperties spawn pose (SPEC-DEBUG-105): position within 1 unit, heading within 1 degree wrap-aware, not measured never equal', () => {
  const tankSlot = slotsOfKind('tank')[0], rs = tickRecordSize(2);
  const orig = makeSyntheticOrig(2, [[[tankSlot, 3]], [[tankSlot, 3]]]);
  for (let t = 0; t < 2; t++) {
    const e = TRACE_HEADER_SIZE + t * rs + TICK_PREFIX_SIZE + tankSlot * ENTITY_STRIDE;
    orig.writeFloatLE(100, e + off('pos_x')); orig.writeFloatLE(-50, e + off('pos_z')); orig.writeFloatLE(0.5, e + off('yaw_deg'));
  }
  const run = (mut) => {
    const trace = [0, 1].map((t) => ({ tick: t, rng: 1, entities: [{ slot: tankSlot, kind: 'tank', active: true, state: 3, parent: -1, pos: [100, 5, -50], yaw: 359.5 }] }));
    mut(trace[0].entities[0]);
    return diffProperties(orig, { trace }, { kinds: ['tank'] });
  };
  assert.deepEqual(run(() => {}).diffs, []);   // 359.5 vs 0.5 is 1 degree apart: equal
  const moved = run((e) => { e.pos[0] += 2; });
  assert.equal(moved.ok, false);
  assert.match(moved.diffs.join('\n'), /tank#0 spawn position: orig \(100\.0, -50\.0\), ours \(102\.0, -50\.0\)/);
  const turned = run((e) => { e.yaw = 2.5; });
  assert.equal(turned.ok, false);
  assert.match(turned.diffs.join('\n'), /tank#0 spawn heading: orig 0\.50, ours 2\.50/);
  assert.match(run((e) => { e.yaw = undefined; }).diffs.join('\n'), /tank#0 spawn heading not measured/);
  assert.match(run((e) => { delete e.pos; }).diffs.join('\n'), /tank#0 spawn position not measured/);
});

test('diffProperties soldier heading is not compared (SPEC-DEBUG-105, LVL-26); jet heading and soldier position still are', () => {
  const soldierSlot = slotsOfKind('infantry')[0], jetSlot = slotsOfKind('jet')[0], rs = tickRecordSize(2);
  const pose = (slot, state, yaw) => {
    const orig = makeSyntheticOrig(2, [[[slot, state]], [[slot, state]]]);
    for (let t = 0; t < 2; t++) {
      const e = TRACE_HEADER_SIZE + t * rs + TICK_PREFIX_SIZE + slot * ENTITY_STRIDE;
      orig.writeFloatLE(100, e + off('pos_x')); orig.writeFloatLE(-50, e + off('pos_z')); orig.writeFloatLE(yaw, e + off('yaw_deg'));
    }
    return orig;
  };
  const run = (kind, slot, state, origYaw, mut) => {
    const trace = [0, 1].map((t) => ({ tick: t, rng: 1, entities: [{ slot, kind, active: true, state, parent: -1, pos: [100, 5, -50], yaw: 0 }] }));
    mut(trace[0].entities[0]);
    return diffProperties(pose(slot, state, origYaw), { trace }, { kinds: [kind] });
  };
  assert.equal(run('soldier', soldierSlot, 1, 0, (e) => { e.yaw = 90; }).ok, true);   // soldier heading 90 apart: no difference
  assert.equal(run('soldier', soldierSlot, 1, 0, (e) => { e.yaw = undefined; }).ok, true);   // not measured: skipped too
  assert.equal(run('jet', jetSlot, 2, 0, (e) => { e.yaw = 90; }).ok, false);   // jet heading still compared
  assert.equal(run('soldier', soldierSlot, 1, 0, (e) => { e.pos[0] += 7; }).ok, true);   // soldier position: 8 unit tolerance (SPEC-DEBUG-105, 2026-12-07)
  assert.match(run('soldier', soldierSlot, 1, 0, (e) => { e.pos[0] += 9; }).diffs.join('\n'), /soldier#0 spawn position: /);
  assert.match(run('jet', jetSlot, 2, 0, (e) => { e.pos[0] += 2; }).diffs.join('\n'), /jet#0 spawn position: /);   // other kinds stay at 1 unit
});

test('bh2-probe --slot isolates game-copy, Wine prefix, and Xvfb display per slot', () => {
  assert.deepEqual(slotPaths(undefined, '/r'), {
    copy: '/r/out/trace/game-copy',
    prefix: '/r/out/wine/prefix',
    displayStart: 90,
  });
  assert.deepEqual(slotPaths(1, '/r'), {
    copy: '/r/out/trace/game-copy-1',
    prefix: '/r/out/wine/prefix-1',
    displayStart: 90,
  });
  assert.deepEqual(slotPaths(3, '/r'), {
    copy: '/r/out/trace/game-copy-3',
    prefix: '/r/out/wine/prefix-3',
    displayStart: 110,
  });
  const p = parseProbeArgs(['--level', '1', '--ticks', '10', '--slot', '2', '--no-build']);
  assert.equal(p.slot, 2);
  assert.equal(p.noBuild, true);

  assert.throws(() => parseProbeArgs(['--level', '1', '--ticks', '10', '--slot', '0']), /usage:/);
  assert.throws(() => parseProbeArgs(['--level', '1', '--ticks', '10', '--run', 'game-copy-2']), /game-copy/);
  const cliBad = spawnSync(process.execPath, ['tools/bh2-probe/run.mjs', '--level', '1', '--ticks', '10', '--slot', '0'], { encoding: 'utf8' });
  assert.equal(cliBad.status, 2);
});

test('runLevelBatch --jobs N parallelizes across slots 1..N and preserves deterministic row order', async () => {
  const tmp = mkdtempSync(path.join(tmpdir(), 'levels-jobs-'));
  try {
    const origBuf = makeSyntheticOrig(2, [[[slotsOfKind('tank')[0], 1]], [[slotsOfKind('tank')[0], 3]]]);
    const activeSlots = new Set();
    let maxConc = 0;
    const seen = [];
    const rows = await runLevelBatch({
      levels: [1, 2],
      seeds: [1, 2],
      ticks: 2,
      jobs: 2,
      outRoot: tmp,
      assetDir: tmp,
      out: path.join(tmp, 'report.md'),
      probeRunner: async ({ level, seed, runName, slot, noBuild }) => {
        assert.ok(slot === 1 || slot === 2, `unexpected slot ${slot}`);
        assert.equal(noBuild, true);
        assert.equal(activeSlots.has(slot), false, `slot ${slot} used concurrently`);
        activeSlots.add(slot);
        maxConc = Math.max(maxConc, activeSlots.size);
        // Make level 1 seed 1 slower so level 2 finishes first if out-of-order, testing row sorting.
        await new Promise((r) => setTimeout(r, level === 1 && seed === 1 ? 40 : 10));
        mkdirSync(path.join(tmp, runName), { recursive: true });
        writeFileSync(path.join(tmp, runName, 'ticks.bin'), origBuf);
        seen.push(`${level}:${seed}:slot${slot}`);
        activeSlots.delete(slot);
      },
      oursRecorder: async () => ({
        header: { t1: { spotlight: false, enemy_total: 10 } },
        trace: [
          { tick: 0, rng: 1, entities: [{ slot: slotsOfKind('tank')[0], kind: 'tank', active: true, state: 1, parent: -1, pos: [0, 0, 0], yaw: 0 }] },
          { tick: 1, rng: 1, entities: [{ slot: slotsOfKind('tank')[0], kind: 'tank', active: true, state: 3, parent: -1, pos: [0, 0, 0], yaw: 0 }] },
        ],
      }),
    });
    assert.equal(maxConc, 2);
    assert.equal(seen.length, 4);
    assert.deepEqual(rows.map((r) => r.level), [1, 2]);
    assert.deepEqual(rows.map((r) => r.seeds), ['1,2', '1,2']);
    const md = readFileSync(path.join(tmp, 'report.md'), 'utf8');
    assert.match(md, /\| 1 \| 1,2 \|/);
    assert.match(md, /\| 2 \| 1,2 \|/);
  } finally {
    rmSync(tmp, { recursive: true, force: true });
  }
});

test('SPEC-DEBUG-105 allowlist gate: exact allowlist passes, unallowlisted diff and stale allowlist fail', () => {
  const mkRow = (level, over = {}) => ({
    level,
    spotlight: 'false (match)',
    spawns: 'match (tank 0)',
    position: 'match',
    heading: 'match',
    states: 'match',
    ...over,
  });

  // Exact allowlist across all 99 levels passes with 0 failures.
  const exactRows = Array.from({ length: 99 }, (_, i) => {
    const lvl = i + 1;
    const allowed = DIFF_ALLOWLIST[lvl] ?? [];
    return mkRow(lvl, {
      ...(allowed.includes('spawns') ? { spawns: 'DIFF: s1 crate count 16/0' } : {}),
      ...(allowed.includes('position') ? { position: 's1: crate#0 spawn position: orig (0.0, 0.0), ours (10.0, 10.0)' } : {}),
      ...(allowed.includes('states') ? { states: 's1: tank#0 state ours G_WANDER (orig 7) @orig t=1, ours t=1' } : {}),
    });
  });
  assert.deepEqual(checkAllowlist(exactRows), []);
  assert.deepEqual(DIFF_ALLOWLIST[73], ['spawns', 'position', 'states']);
  assert.equal(DIFF_ALLOWLIST[82], undefined);
  assert.deepEqual(DIFF_ALLOWLIST[81], ['states']);
  assert.equal(DIFF_ALLOWLIST[88], undefined);

  // New diff outside allowlist fails and names the level.
  for (const [field, val] of [
    ['position', 's1: tank#0 spawn position: orig (0.0, 0.0), ours (5.0, 0.0)'],
    ['heading', 's1: tank#0 spawn heading: orig 0.00, ours 5.00'],
    ['spawns', 'DIFF: s1 tank count 1/0'],
    ['states', 's1: tank#0 state ours G_DRIVE (orig 1) @orig t=0, ours t=0'],
  ]) {
    const f = checkAllowlist([mkRow(1, { [field]: val })]);
    assert.equal(f.length, 1);
    assert.match(f[0], /level 1/);
    assert.match(f[0], new RegExp(field));
  }

  // Allowlisted level with an extra unallowlisted diff fails and names the level.
  const extra = checkAllowlist([mkRow(61, { spawns: 'DIFF: s1 crate count 16/0', heading: 's1: c130#0 spawn heading: diff' })]);
  assert.equal(extra.length, 1);
  assert.match(extra[0], /level 61.*heading/);

  // Stale allowlist entry (allowlisted level that now matches) fails and names the level.
  const stale = checkAllowlist([mkRow(61)]);
  assert.equal(stale.length, 1);
  assert.match(stale[0], /level 61.*stale.*spawns/);
});
