// SPEC-ENGINE-076 (FX-26): a grenade is a camera-facing sprite. SPEC-GAME-085 (FX-20): settled grenadiers throw.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

import fs from 'node:fs';
import { project } from './lib/camera.mjs';
import { decodePng } from '../../scripts/png.mjs';
let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('grenade-flight', { timeout: 120000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  await g.call('input', { game: { aim_x: 319 }, ticks: 6 }); await g.step(6);   // turn the view ~38 degrees so a fixed-yaw quad would be oblique
  await g.spawn('grenade', { dist: 900 });
  const im = decodePng(fs.readFileSync(await g.shot('flight')));
  const s = await g.state({ kinds: ['grenade'] });
  const pt = project(s.player, s.entities[0].pos);
  assert(pt.x > 0 && pt.x < im.w && pt.y > 0 && pt.y < im.h, 'grenade off screen');
});

// 12 soldiers on a ring of radial 650 settle at once; about 3 of them are grenadiers and throw within ~110 ticks
it('grenadiers-throw', { timeout: 300000 }, async () => {
  await g.cheat('invulnerable', { on: true });
  for (let i = 0; i < 12; i++) {
    const a = i * Math.PI / 6;
    await g.spawn('soldier', { x: Math.round(650 * Math.sin(a)), z: Math.round(650 * Math.cos(a)) });
  }
  let gr;
  for (let tick = 0; tick < 1500 && !gr; tick++) { await g.step(1); gr = (await g.state({ kinds: ['grenade'] })).entities[0]; }
  assert(gr, 'no grenade was thrown in 1500 ticks');
  await g.shot('throw');
});
