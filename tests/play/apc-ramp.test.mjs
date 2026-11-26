// SPEC-ENGINE-075: the APC and CH53 ramps hinge about X; review shots from the side at ramp 0 / 60 / 120 and CH53 35 (no baseline until FX-25).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

import { sideCam } from './lib/camera.mjs';
let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

const get = async (kind, slot) => (await g.state({ kinds: [kind] })).entities.find((e) => e.slot === slot);

it('apc-ramp', { timeout: 300000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  const slot = await g.spawn('apc1', { x: 3000, z: 3000 });
  let e;
  for (let i = 0; i < 900 && (e = await get('apc1', slot)).state < 9; i++) await g.step(1);   // orig 9 = ramp raising
  assert.equal(e.state, 9, 'APC never started its ramp');
  const seen = [];
  await g.record('1', async () => {
    await sideCam(g, e, { back: 150 });
    for (const want of [0, 60, 120]) {
      while ((e = await get('apc1', slot)).ramp < want - 1e-3 && e.state === 9) await g.step(1);
      seen.push(e.ramp); await g.shot(`ramp-${want}`);
    }
    await g.step(20);
  }, 2);
  assert(seen[1] >= 60 && seen[2] >= 120 - 1e-3, `ramp did not reach 60 / 120: ${seen}`);
});

it('ch53-ramp', { timeout: 300000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  const slot = await g.spawn('ch53');
  let e, n = 0;
  while ((e = await get('ch53', slot)).ramp < 35 - 1e-3) { await g.step(1); assert(++n < 3000, 'CH53 never opened its ramp'); }
  await sideCam(g, e, { back: 150, dist: 1800 });
  await g.shot('ch53-ramp-35');
});
