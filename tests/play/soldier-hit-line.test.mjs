// SPEC-GAME-086 smoke: one burst tick at three soldiers 100 apart never kills more than one (the box is 60 wide).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('soldier-hit-line', { timeout: 120000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  await g.cheat('infinite_ammo', { on: true });
  for (const x of [-100, 0, 100]) await g.spawn('soldier', { x, z: 3000 });
  await g.call('input', { game: { fire: true }, ticks: 1 });
  await g.step(1);
  await g.step(14);
  const es = (await g.state({ kinds: ['soldier'], all: true })).entities;
  const dead = es.filter((e) => e.state === 7).length;               // SO_DYING
  assert(es.length === 3 && dead <= 1, `expected at most 1 of 3 dead, got ${dead} (${es.length} soldiers)`);
});
