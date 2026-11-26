// SPEC-GAME-081: CH53 offload: leavings 13 +-1 ticks apart (one gap of 14 allowed).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

import { exitQueue } from './lib/queue.mjs';
let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('ch53-exit-queue', { timeout: 300000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  const slot = await g.spawn('ch53');
  // orig 8 = offload wait (ramp open, soldiers released)
  await g.waitUntil(async () => (await g.state({ kinds: ['ch53'] })).entities.some((e) => e.slot === slot && e.state === 8), 3000, 1);
  await exitQueue(g, { slot, gap: 13, tol: 1, ticks: 110, shot: 'exit', shotAt: 50, offsets: [290, 210, 130, 50, -30, -110] });
});
