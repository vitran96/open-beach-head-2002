// SPEC-GAME-008 / spawning "win condition": killing the whole level wins it and the run moves to the next level.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('kill_level wins level 1 and level 2 starts', async () => {
  await g.step(5);
  assert.ok((await g.state()).enemy_total > 0);
  await g.cheat('kill_level');
  await g.waitUntil(async () => (await g.state()).level === 2, 900);
  assert.equal((await g.state()).screen, 'play');
});
