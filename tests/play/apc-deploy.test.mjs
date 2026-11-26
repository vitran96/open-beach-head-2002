// A spawned APC1 drives in, halts inside 2800 of the gun and unloads its 6 soldiers (SPEC-GAME-016).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('apc-deploy', { timeout: 120000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  const soldiers = async () => (await g.state({ kinds: ['soldier'] })).entities.length;
  const before = await soldiers();
  const slot = await g.spawn('apc1', { x: 0, z: 6000 });
  // orig 7 halt, 8 brake wait, 9 ramp, 10 (0xA) wait: the unit has halted and deploys
  await g.waitUntil(async () => (await g.state({ kinds: ['apc1'] })).entities.some((e) => e.slot === slot && e.state === 10), 600, 5);
  const n = (await soldiers()) - before;
  assert.equal(n, 6, `expected 6 new soldiers, got ${n}`);
});
