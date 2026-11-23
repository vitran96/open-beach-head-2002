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
