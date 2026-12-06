// SPEC-ENGINE-090: the parachute canopy (object 294) is drawn with back-face culling, so its underside shows the inner shell (negated normals, dark).
// Level 2 seed 1 tick 641 (the shot-para pair): the lower canopy's rim band at x 633..672, y 167..170 is dark in the original (grey 43), light grey without culling.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { startGame, stopGame } from './lib/game.mjs';
import { decodePng } from '../../scripts/png.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 2, seed: 1, size: '800x600' }, t); });
afterEach(async (t) => { await stopGame(g, t); });

it('canopy underside is dark, the dome from outside stays light', { timeout: 90000 }, async () => {
  await g.call('pause', { on: true });
  await g.call('level', { n: 2, seed: 1 });
  await g.step(641);
  const { w, data, bpp } = decodePng(fs.readFileSync(await g.shot('para')));
  const grey = (x0, y0, bw, bh) => { let s = 0, n = 0; for (let y = y0; y < y0 + bh; y++) for (let x = x0; x < x0 + bw; x++) { const o = (y * w + x) * bpp; s += (data[o] + data[o + 1] + data[o + 2]) / 3; n++; } return s / n; };
  const rim = grey(633, 167, 40, 4), dome = grey(633, 150, 40, 6);
  assert.ok(rim < 75, `underside rim is dark (mean ${rim.toFixed(0)}; orig 43)`);
  assert.ok(dome > 120, `dome seen from outside stays light (mean ${dome.toFixed(0)})`);
});
