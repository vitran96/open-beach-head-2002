// SPEC-ENGINE-091: an APC killed beyond 400 spawns the ExplodeA fireball and 13 black debris chunks. Level 3 seed 3 tick 785 (the w3-shatter
// pair): slot 75 dies at tick 772; without the fireball the box x 300..340, y 400..440 shows grass (blue ~100), with it orange (orig 253/164).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { startGame, stopGame } from './lib/game.mjs';
import { decodePng } from '../../scripts/png.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 3, seed: 3, size: '800x600' }, t); });
afterEach(async (t) => { await stopGame(g, t); });

it('a destroyed APC shows a fireball and black debris', { timeout: 120000 }, async () => {
  await g.call('pause', { on: true });
  await g.call('level', { n: 3, seed: 3 });
  await g.step(785);
  const { w, data, bpp } = decodePng(fs.readFileSync(await g.shot('fireball')));
  let r = 0, b = 0, n = 0, dark = 0;
  for (let y = 400; y < 440; y++) for (let x = 300; x < 340; x++) { const o = (y * w + x) * bpp; r += data[o]; b += data[o + 2]; n++; }
  for (let y = 200; y < 330; y++) for (let x = 380; x < 500; x++) { const o = (y * w + x) * bpp; if (data[o] < 30 && data[o + 1] < 30 && data[o + 2] < 30) dark++; }
  assert.ok(r / n > 230 && b / n > 140, `fireball covers the box (mean R ${(r / n).toFixed(0)}, B ${(b / n).toFixed(0)}; grass gives B about 100)`);
  assert.ok(dark > 2000, `black debris pieces in the box (${dark} dark pixels; unlit pieces give about 3000, lit ones under 1500)`);
});
