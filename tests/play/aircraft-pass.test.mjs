// A jet and a cobra must stay in `state` (active) for their whole pass while within 20000 of the gun; neither has a leave rule inside that box.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

const near = (e) => Math.max(Math.abs(e.pos[0]), Math.abs(e.pos[2])) < 20000;

it('aircraft-pass', { timeout: 180000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  const slots = { jet: await g.spawn('jet'), cobra: await g.spawn('cobra') };
  const seen = { jet: 0, cobra: 0 };
  for (let i = 0; i < 80; i++) {                                  // 800 ticks, checked every 10
    await g.step(10);
    const es = (await g.state({ all: true })).entities;
    for (const k of ['jet', 'cobra']) {
      const e = es.find((x) => x.slot === slots[k]);
      assert(e, `${k} slot freed at tick ${i * 10 + 10}`);
      if (e.active) seen[k]++;
      assert(e.active || !near(e), `${k} vanished at tick ${i * 10 + 10} while near the gun (pos ${e.pos.map(Math.round)}, kind ${e.kind})`);
    }
  }
  assert(seen.jet > 0 && seen.cobra > 0, 'neither aircraft was ever active');
});
