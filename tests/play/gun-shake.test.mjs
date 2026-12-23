// SPEC-ENGINE-083: the gun and crosshair keep the unshaken yaw while the camera shakes, so on the first shake tick the crosshair sits
// about tan(2 deg) x 800 = 28 px left of its rest position at 800x600 (L4 seed 1 takes the 5-point hit at tick 325). Fails when the
// Mount follows the shaken view.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { startGame, stopGame } from './lib/game.mjs';
import { decodePng } from '../../scripts/png.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 4, seed: 1, size: '800x600' }, t); });
afterEach(async (t) => { await stopGame(g, t); });

async function crossX(name) {   // centre of the pink crosshair ring (bbox of strongly red pixels around the screen centre)
  const { w, data, bpp } = decodePng(fs.readFileSync(await g.shot(name)));
  let x0 = 1e9, x1 = -1;
  for (let y = 255; y < 345; y++) for (let x = 330; x < 470; x++) {
    const o = (y * w + x) * bpp;
    if (data[o] > data[o + 1] + 35 && data[o] > data[o + 2] + 10 && data[o] > 180) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); }
  }
  assert.ok(x1 > x0, 'crosshair not found');
  return (x0 + x1) / 2;
}

it('crosshair is displaced by the camera shake and returns to rest', { timeout: 90000 }, async () => {
  await g.call('pause', { on: true });
  await g.call('level', { n: 4, seed: 1 });   // the same start as the trace (a plain launch seeds differently)
  let t = 0, sh = 0;
  for (; t < 1500 && !sh; t++) { await g.step(1); sh = (await g.state({ shake: true })).player.shake; }
  assert.ok(sh !== 0, 'expected a hit that shakes the view in L4');
  const rest = await crossX('rest');          // the hit tick: the view is shaken from the next tick on (CamMatrix runs first)
  await g.step(1);
  const shaken = await crossX('shaken');
  assert.ok(rest - shaken > 18 && rest - shaken < 38, `crosshair moved ${rest - shaken} px left at the first shaken tick (expected about 28)`);
  for (let i = 0; i < 60 && (await g.state({ shake: true })).player.shake !== 0; i++) await g.step(1);   // a fixed wait can land in the next hit's shake
  assert.equal((await g.state({ shake: true })).player.shake, 0);
  const after = await crossX('after');
  assert.ok(Math.abs(after - rest) < 3, `crosshair back at rest after the shake decays: ${after} vs ${rest}`);
});
