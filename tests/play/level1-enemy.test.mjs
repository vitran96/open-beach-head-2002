// Level 1 starts with ENEMY 38; the start screenshot stays within 2% of a baseline (out/play/baselines, never in the repo; delete it to re-baseline).
import fs from 'node:fs';
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

import { decodePng, pngDiff } from '../../scripts/png.mjs';
let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('level1-enemy', async () => {
  await g.step(1);
  const s = await g.state();
  assert.equal(s.enemy, 38);
  assert.equal(s.enemy_total, 38);
  assert.equal((await g.stats()).enemy, 38);
  await g.record('1', () => g.step(5));
  const shot = await g.shot('start'), base = 'out/play/baselines/level1-enemy/start.png';
  if (!fs.existsSync(base)) { fs.mkdirSync('out/play/baselines/level1-enemy', { recursive: true }); fs.copyFileSync(shot, base); return; }
  const d = pngDiff(decodePng(fs.readFileSync(shot)), decodePng(fs.readFileSync(base)));
  assert(d <= 0.02, `start shot differs from the baseline in ${(d * 100).toFixed(2)}% of pixels`);
});
