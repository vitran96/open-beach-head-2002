// set_shield sets the shield; invulnerable then refills it.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('shield-cheat', async () => {
  await g.cheat('set_shield', { value: 50 });
  assert.equal((await g.state()).player.shield, 50);
  await g.cheat('invulnerable', { on: true });
  await g.step(1);
  assert.equal((await g.state()).player.shield, 100);
});
