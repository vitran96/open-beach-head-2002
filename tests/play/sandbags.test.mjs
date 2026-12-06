// SPEC-ENGINE-088: the Geometry.3D SandBags ring (slot 532, concrete texture, Translate 0 640 0) is drawn around the player's eye.
// Looking straight down at 800x600 the bottom centre of the screen is the grey concrete ring; without it that is tan terrain.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { startGame, stopGame } from './lib/game.mjs';
import { decodePng } from '../../scripts/png.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 3, seed: 2, size: '800x600' }, t); });
afterEach(async (t) => { await stopGame(g, t); });

it('the sandbag ring shows grey concrete under the view when looking down', { timeout: 90000 }, async () => {
  await g.call('pause', { on: true });
  await g.call('level', { n: 3, seed: 2 });
  await g.call('input', { 'game.aim_y': 110 });   // the b5-soldiers pair's look-down
  await g.step(21);
  await g.call('input', { 'game.aim_y': 0 });
  const pitch = (await g.state()).player.pitch; assert.ok(Math.abs(pitch) > 20, `view is pitched (${pitch})`);
  const { w, data, bpp } = decodePng(fs.readFileSync(await g.shot('down')));
  let r = 0, gr = 0, b = 0, n = 0;
  for (let y = 520; y < 560; y++) for (let x = 100; x < 300; x++) { const o = (y * w + x) * bpp; r += data[o]; gr += data[o + 1]; b += data[o + 2]; n++; }
  r /= n; gr /= n; b /= n;
  assert.ok(Math.abs(r - b) < 25 && Math.abs(gr - b) < 25, `bottom-left patch is grey (mean ${r | 0},${gr | 0},${b | 0}), tan terrain has red well above blue`);
});
