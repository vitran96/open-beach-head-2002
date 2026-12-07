// SPEC-UI-072b: score rows are drawn in Comic Relief (data/fonts), not raylib's default font. "BEACH HEAD" (row 1, x from 154) is
// 103 px wide with its ink top at y 155 in Comic Relief, 100 px and y 152 in the default font; the check fails when the font is not loaded.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { startGame, stopGame } from './lib/game.mjs';
import { decodePng } from '../../scripts/png.mjs';

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let g;
beforeEach(async (t) => { g = await startGame({ ui: true, size: '640x480' }, t); });
afterEach(async (t) => { await stopGame(g, t); });

it('ui-score-rows-comic-relief', async () => {
  await g.call('pause', { on: false });
  await g.call('ui', { screen: 'scores' });
  await sleep(600);
  const { w, data, bpp } = decodePng(fs.readFileSync(await g.shot('ui-font')));
  let x0 = 1e9, x1 = -1, y0 = 1e9, y1 = -1;
  for (let y = 144; y < 166; y++) for (let x = 140; x < 330; x++) {   // score rows start at y 144 (draw_scores, UI-10: ui-scores pair 4.91 -> 4.47 %)
    const o = (y * w + x) * bpp;
    if (data[o] > 215 && data[o + 1] > 215 && data[o + 2] > 215) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
  }
  const width = x1 - x0 + 1;
  assert.ok(width >= 102 && width <= 106 && y0 >= 150, `first score row: ${width} px wide, ink top y ${y0} (Comic Relief: 103 wide, top 151; default font: 100 wide, top 148)`);
});
