// SPEC-ENGINE-074: a tank beyond the old 5288 cull (z 5900) is drawn as soon as it exists.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

import { project, boxDiff } from './lib/camera.mjs';
let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('far-units-drawn', { timeout: 120000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  const before = await g.shot('before');
  const slot = await g.spawn('tank', { x: 700, z: 5900 });
  await g.step(1);
  const after = await g.shot('after');
  const s = await g.state();
  const e = s.entities.find((x) => x.slot === slot);
  const pt = project(s.player, e.pos);
  const d = boxDiff(before, after, pt.x, pt.y);
  assert(d > 0.01, `tank not drawn: box diff ${(d * 100).toFixed(2)}% at ${pt.x.toFixed(0)},${pt.y.toFixed(0)}`);
});
