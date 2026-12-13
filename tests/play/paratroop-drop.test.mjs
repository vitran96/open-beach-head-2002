// SPEC-GAME-082: a paratrooper hangs (state 1) and falls 10 per tick: 370..580 ticks from the C130 altitudes 4000..6047, then lands (state 10) and chooses.
// Level 2: its own C130 carries troops (level 1's is commented out, and a spawned extra one has no cargo).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

const FALL = 1, LAND = 10;
let g;
beforeEach(async (t) => { g = await startGame({ level: 2, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('paratroop-drop', { timeout: 400000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  const soldiers = async () => (await g.state({ kinds: ['soldier'] })).entities;
  let s, waited = 0;
  while (!(s = (await soldiers()).find((e) => e.state === FALL))) { assert(++waited < 700, 'no paratrooper within 3500 ticks'); await g.step(5); }
  const id = s.slot, y0 = s.pos[1];
  let ticks = 0, e = s;
  let rec = false;
  try {
    while (e && e.state === FALL) {
      if (!rec && ticks >= Math.floor((y0 - 400) / 10) - 15) { await g.call('record_start', { dir: `out/rec/${g.run}/${g.name}/1`, every: 1 }); rec = true; }
      await g.step(1); ticks++; e = (await soldiers()).find((x) => x.slot === id);
    }
  } finally { if (rec) await g.call('record_stop').catch(() => {}); }
  assert(e && e.state === LAND, `expected the land state, got ${e && e.state}`);
  assert(ticks >= 370 - 40 && ticks <= 580, `fall of ${ticks} ticks is outside 330..580`);
  await g.step(10);
  e = (await soldiers()).find((x) => x.slot === id);
  assert(e && e.state !== LAND && e.state !== FALL, 'soldier did not leave the land state after 10 ticks');
});

// SPEC-ENGINE-093 (W2-C7b): hanging trooper offset from carrier equals C.mat * (0, -300, 0) with C.yaw = C130.yaw.
it('hang_offset_matches_carrier_mat', { timeout: 120000 }, async () => {
  let prevC130 = null, s = null, c130 = null;
  for (let i = 0; i < 3500; i++) {
    const st = await g.state({ kinds: ['soldier', 'c130'] });
    s = st.entities.find((e) => e.kind === 'soldier' && e.state === FALL);
    c130 = st.entities.find((e) => e.kind === 'c130');
    if (s && prevC130) break;
    prevC130 = c130 || prevC130;
    await g.step(c130 ? 1 : 5);
  }
  assert(s && prevC130, 'no paratrooper dropped while C130 active');
  const yw = (prevC130.yaw * Math.PI) / 180;
  const p = (44.64 * Math.PI) / 180; // carrier_pass first tick: 45 -> 44.64 deg
  const dx = s.pos[0] - prevC130.pos[0], dy = s.pos[1] - (prevC130.pos[1] - 10), dz = s.pos[2] - prevC130.pos[2];
  const proj = dx * Math.sin(yw) + dz * Math.cos(yw);
  const expHoriz = -300 * Math.sin(p), expY = -300 * Math.cos(p);
  assert(Math.abs(proj - expHoriz) < 40, `horizontal swing ${proj.toFixed(1)} != ${expHoriz.toFixed(1)} (unrotated or yaw+180)`);
  assert(Math.abs(dy - expY) < 20, `vertical hang offset ${dy.toFixed(1)} != ${expY.toFixed(1)}`);
});
