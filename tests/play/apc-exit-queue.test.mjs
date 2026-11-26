// SPEC-GAME-080: the six soldiers leave the exit state (state 9) one at a time, 10 ticks apart, behind the hull.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

import { exitQueue } from './lib/queue.mjs';
let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('apc-exit-queue', { timeout: 240000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  const slot = await g.spawn('apc1', { x: 0, z: 6000 });
  // orig 9 = ramp raising, 10 (0xA) = wait (set on the deploy tick)
  await g.waitUntil(async () => (await g.state({ kinds: ['apc1'] })).entities.some((e) => e.slot === slot && e.state === 10), 900, 1);
  await exitQueue(g, { slot, gap: 10, tol: 1, ticks: 90, shot: 'exit', shotAt: 40 });
});
