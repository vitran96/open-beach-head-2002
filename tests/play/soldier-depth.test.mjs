// SPEC-ENGINE-089: the sprite pass never writes depth. Level 3 seed 2 tick 1600 (the b5-soldiers pair, view pitched down) has a soldier
// at screen x 365..395 in frame 86; with the batch drawn after the depth mask was restored, the soldier next to it cut its right half off.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { startGame, stopGame } from './lib/game.mjs';
import { decodePng } from '../../scripts/png.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 3, seed: 2, size: '800x600' }, t); });
afterEach(async (t) => { await stopGame(g, t); });

it('a soldier sprite is drawn whole, not cut by a neighbour quad', { timeout: 120000 }, async () => {
  await g.call('pause', { on: true });
  await g.call('level', { n: 3, seed: 2 });
  await g.step(1580);
  await g.call('input', { 'game.aim_y': 110 });
  await g.step(21);
  const { w, data, bpp } = decodePng(fs.readFileSync(await g.shot('soldier-depth')));
  let sum = 0, n = 0;
  for (let y = 230; y < 260; y++) for (let x = 386; x < 396; x++) { const o = (y * w + x) * bpp; sum += (data[o] + data[o + 1] + data[o + 2]) / 3; n++; }
  const mean = sum / n;   // dark uniform when the soldier is whole (orig about 75 of 255), bright grass when cut (105)
  assert.ok(mean < 92, `soldier body covers the box (mean grey ${mean.toFixed(0)}; cut sprite gives about 105)`);
});
