// Esc in play returns to the front-end.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('esc-menu', async () => {
  await g.step(3);
  await g.call('key', { key: 'ESCAPE' });
  await g.step(5);
  assert.equal((await g.call('hello')).screen, 'menu');
});
