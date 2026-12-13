// node --test tools/trace/p9/wpn14.test.mjs   (WPN-14/15/17 missile compare on synthetic pairs; every mutation must FAIL and name its item and tick)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { origView, oursView, runScenario } from './wpn14.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'wpn14.mjs');

// wpn-missile: presses at t=2 and t=6; missile 1 (rail +100) born t=2 on slot 0x1d6, missile 2 (rail -100) born t=6 on 0x1d7.
// Each flies 280 units per tick in +Z for 4 ticks at Y 798.
const N = 12, LIFE = 4, PRESSES = [2, 6];
const FLIGHTS = [{ birth: 2, x: 100, slot: 0x1d6, oslot: 300 }, { birth: 6, x: -100, slot: 0x1d7, oslot: 301 }];
const ammoAt = (t) => (t >= 6 ? 18 : t >= 2 ? 19 : 20);
const alive = (f, t) => t >= f.birth && t < f.birth + LIFE;
const posOf = (f, t) => [f.x, 798, 280 * (t - f.birth)];

function smokeEvents() {
  const ev = [];
  for (const f of FLIGHTS) for (let t = f.birth + 1; t <= f.birth + LIFE; t++) ev.push({ tick: t, type: 'fx_smoke', arg: 0 });
  return ev;
}
function oursMissile(mut = () => {}) {
  const trace = [];
  for (let t = 0; t < N; t++) {
    const entities = FLIGHTS.filter((f) => alive(f, t)).map((f) => ({ slot: f.oslot, kind: 'missile', active: true, state: 0, pos: posOf(f, t) }));
    trace.push({ tick: t, player: { missiles: ammoAt(t) }, entities });
  }
  const j = { trace, events: smokeEvents() }; mut(j); return j;
}
const origMissile = () => origView({
  n: N, exfar: null,
  smoke: Array.from({ length: N }, (_, t) => FLIGHTS.filter((f) => t > f.birth && t <= f.birth + LIFE).length),
  ent: (t, s) => { const f = FLIGHTS.find((x) => x.slot === s && alive(x, t)); return f ? { active: 1, x: posOf(f, t)[0], y: 798, z: posOf(f, t)[2] } : { active: 0, x: 0, y: 0, z: 0 }; },
  st: () => ({ state: 0 }),
  ammo: (t) => ammoAt(t),
});

// wpn-missile-jet: one jet on slot 0x75 at (0, 2000, 2000) alive t=0..7, and one missile on 0x1d6 moving +280/tick in +Z
// (at z=1520 on t=6, z=1800 on t=7 -> extrapolated z=2080 on t=8, dist 80 < 300), both shattered on t=8 with ExFar on t=8.
const jetOrig = () => origView({
  n: N, exfar: [8],
  ent: (t, s) => {
    if (s === 0x75 && t < 8) return { active: 1, x: 0, y: 2000, z: 2000 };
    if (s === 0x1d6 && t < 8) return { active: 1, x: 0, y: 2000, z: 1800 - 280 * (7 - t) };
    return { active: 0, x: 0, y: 0, z: 0 };
  },
  st: () => ({ state: 0 }), ammo: () => 20,
});
const oursJet = (mut = () => {}) => {
  const trace = [];
  for (let t = 0; t < N; t++) trace.push({ tick: t, entities: t < 8 ? [
    { slot: 0x75, kind: 'jet', active: true, state: 0, pos: [0, 2000, 2000] },
    { slot: 300, kind: 'missile', active: true, state: 0, pos: [0, 2000, 1800 - 280 * (7 - t)] },
  ] : [] });
  const j = { trace, events: [{ tick: 8, type: 'snd_exfar', arg: 0 }] }; mut(j); return j;
};

// wpn-missile-sold: soldier 0x166 in blast band (orig 0x46..0x48, ours SO_BLAST 8) on t=3..6; soldier 0x167 never.
const SOLD = (t) => (t >= 3 && t <= 6 ? 'blast' : 'idle');
const soldOrig = () => origView({
  n: N, exfar: null,
  ent: () => ({ active: 1, x: 0, y: 0, z: 0 }),
  st: (t, s) => ({ state: s === 0x166 && SOLD(t) === 'blast' ? (t % 2 ? 0x48 : 0x46) : 3 }),
  ammo: () => 20,
});
const oursSold = (mut = () => {}) => {
  const trace = [];
  for (let t = 0; t < N; t++) trace.push({ tick: t, entities: [
    { slot: 0x166, kind: 'soldier', active: true, state: SOLD(t) === 'blast' ? 8 : 3, pos: [0, 0, 0] },
    { slot: 0x167, kind: 'soldier', active: true, state: 3, pos: [5, 0, 0] },
  ] });
  const j = { trace }; mut(j); return j;
};

const run = (scenario, orig, j, presses = PRESSES) => runScenario(scenario, orig, oursView(j), presses);
const item = (rs, k) => rs.find((r) => r.item === k);

test('unmodified synthetic pairs pass every item of their scenario', () => {
  for (const r of run('wpn-missile', origMissile(), oursMissile())) assert.equal(r.ok, true, `item ${r.item}: ${r.lines.join('\n')}`);
  for (const r of run('wpn-missile-jet', jetOrig(), oursJet(), [])) assert.equal(r.ok, true, `item ${r.item}: ${r.lines.join('\n')}`);
  for (const r of run('wpn-missile-sold', soldOrig(), oursSold(), [])) assert.equal(r.ok, true, `item ${r.item}: ${r.lines.join('\n')}`);
});

test('item 1 FAILs and names tick 7 when our missile drop moves one tick later', () => {
  const r = item(run('wpn-missile', origMissile(), oursMissile((j) => { j.trace[6].player.missiles = 19; })), 1);
  assert.equal(r.ok, false);
  assert.match(r.lines.join('\n'), /press #2.*ours drop t=7/);
});

test('item 1 FAILs when a press is missing its drop (no press list also FAILs)', () => {
  assert.equal(item(run('wpn-missile', origMissile(), oursMissile(), []), 1).ok, false);
});

test('item 2 FAILs and names launch #2 when our second missile is on the +100 rail', () => {
  const r = item(run('wpn-missile', origMissile(), oursMissile((j) => { j.trace[6].entities[0].pos[0] = 100; j.trace[7].entities[0].pos[0] = 100; j.trace[8].entities[0].pos[0] = 100; j.trace[9].entities[0].pos[0] = 100; })), 2);
  assert.equal(r.ok, false);
  assert.match(r.lines.join('\n'), /launch #2 .*FAIL/);
});

test('item 3 FAILs and names tick 4 when our missile step is 285 instead of 280', () => {
  const r = item(run('wpn-missile', origMissile(), oursMissile((j) => { for (let t = 4; t < 6; t++) j.trace[t].entities[0].pos[2] += 5; })), 3);
  assert.equal(r.ok, false);
  assert.match(r.lines.join('\n'), /first over at t=4/);
});

test('item 4 FAILs and names tick 8 when our ExFar is one tick late', () => {
  const r = item(run('wpn-missile-jet', jetOrig(), oursJet((j) => { j.events[0].tick = 9; }), []), 4);
  assert.equal(r.ok, false);
  assert.match(r.lines.join('\n'), /t=8\/8 .*ExFar orig true ours false.*FAIL/);
});

test('item 4 FAILs when the missile misses the < 300 sphere around the jet', () => {
  const r = item(run('wpn-missile-jet', jetOrig(), oursJet((j) => {
    for (let t = 0; t < 8; t++) j.trace[t].entities[1].pos[0] = 500;
  }), []), 4);
  assert.equal(r.ok, false);
  assert.match(r.lines.join('\n'), /t=8\/none .*FAIL/);
});

test('item 4 FAILs when the original has no ExFar record (sound.bin not recorded)', () => {
  const o = jetOrig(); o.exfar = null;
  assert.equal(item(run('wpn-missile-jet', o, oursJet(), []), 4).ok, false);
});

test('item 5 FAILs and names soldier 0x166 with enter tick 4 when our blast starts one tick late', () => {
  const r = item(run('wpn-missile-sold', soldOrig(), oursSold((j) => { j.trace[3].entities[0].state = 3; }), []), 5);
  assert.equal(r.ok, false);
  assert.match(r.lines.join('\n'), /soldier slot 0x166 \| orig enter-exit 3-7 .*ours 4-7 \| FAIL/);
});

test('item 6 FAILs and names tick 2 when our smoke emits on launch tick 2', () => {
  const r = item(run('wpn-missile', origMissile(), oursMissile((j) => { j.events.push({ tick: 2, type: 'fx_smoke', arg: 0 }); })), 6);
  assert.equal(r.ok, false);
  assert.match(r.lines.join('\n'), /first diff at t=2 \(0 vs 1\) \| FAIL/);
});

test('--help exits 0; missing scenario exits 2; missing run data exits 1', () => {
  assert.equal(spawnSync(process.execPath, [script, '--help'], { encoding: 'utf8' }).status, 0);
  assert.equal(spawnSync(process.execPath, [script], { encoding: 'utf8' }).status, 2);
  const r = spawnSync(process.execPath, [script, '--scenario', 'wpn-missile-jet', '--orig', '/nonexistent-wpn14', '--ours', '/nonexistent-wpn14/ours.json'], { encoding: 'utf8' });
  assert.equal(r.status, 1);
  assert.match(r.stderr, /missing data/);
});
