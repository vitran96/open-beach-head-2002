// Night visuals & output sizing play tests: NGT-02, NGT-03 (C130 / unlisted), NGT-06, NGT-09, VIS-01.
import { it, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { startGame, stopGame } from './lib/game.mjs';
import { decodePng } from '../../scripts/png.mjs';
import { project } from './lib/camera.mjs';

let g;
afterEach((t) => stopGame(g, t));

const px = (im, x, y) => {
  const i = (Math.round(y) * im.w + Math.round(x)) * im.bpp;
  return [im.data[i], im.data[i + 1], im.data[i + 2]];
};

it('VIS-01 1024x768 control output', { timeout: 120000 }, async (t) => {
  g = await startGame({ level: 4, seed: 1, size: '1024x768' }, t);
  await g.step(1);
  const s = await g.state({ colors: true });
  assert.equal(s.image_w, 1024); assert.equal(s.image_h, 768);
  assert.deepEqual(s.view, [0, 0, 1024, 768]);
  const im = decodePng(fs.readFileSync(await g.shot('vis01-1024')));
  assert.equal(im.w, 1024); assert.equal(im.h, 768);
  // Top-right ENEMY bar (x = 528 + (1024-640) + 10 = 922, y = 16) is orange-red [255,64,0], not 800x600 black border
  assert.deepEqual(px(im, 922, 16), [255, 64, 0]);
  // Right-side sky (950, 200) is non-black
  assert.ok(px(im, 950, 200)[2] > 50, `expected sky blue at (950,200), got ${px(im, 950, 200)}`);
});

it('NGT-02 and NGT-09 spotlight and FLARES bar', { timeout: 120000 }, async (t) => {
  g = await startGame({ level: 24, seed: 1 }, t);   // night + spotlight, FLARES 5
  await g.step(1);
  const cone = decodePng(fs.readFileSync(await g.shot('ngt07-cone')));
  assert.ok(px(cone, 400, 350)[1] > 55, `NGT-07 Half-Lambert spotlight cone terrain must be bright, got ${px(cone, 400, 350)}`);
  assert.deepEqual(px(cone, 100, 350), [0, 0, 0], 'NGT-08 terrain outside spotlight cone must be black');
  await g.call('input', { 'game.aim_y': 60 });
  const slot = await g.spawn('tank', { x: 0, z: 2000, hold: true });
  await g.step(1);
  const lit = (await g.state({ kinds: ['tank'], colors: true })).entities.find((e) => e.slot === slot);
  assert.ok(lit && Math.max(...lit.color) > 0, `spotlight on at shield 100: ${lit?.color}`);

  // NGT-09: FLARES 5 -> bar width 20 (x 120..139, y 578..591), bottom rows below text are pure red [255,0,0]
  const im5 = decodePng(fs.readFileSync(await g.shot('ngt09-f5')));
  assert.deepEqual(px(im5, 125, 590), [255, 0, 0]);

  await g.cheat('set_ammo', { weapon: 'flares', value: 10 });
  await g.cheat('set_shield', { value: 25 });
  await g.step(1);
  const off = (await g.state({ kinds: ['tank'], colors: true })).entities.find((e) => e.slot === slot);
  assert.deepEqual(off.color, [0, 0, 0], 'spotlight off below shield 26');

  // NGT-09: FLARES 10 -> bar width 40 (x 120..159), amber [160,144,0]
  const im10 = decodePng(fs.readFileSync(await g.shot('ngt09-f10')));
  assert.deepEqual(px(im10, 155, 590), [160, 144, 0]);

  // NGT-02: shield 26 turns spotlight back on
  await g.cheat('set_shield', { value: 26 });
  await g.step(1);
  const on = (await g.state({ kinds: ['tank'], colors: true })).entities.find((e) => e.slot === slot);
  assert.ok(Math.max(...on.color) > 0, `spotlight back on at shield 26: ${on.color}`);
});

it('NGT-06 unlit night foliage silhouette', { timeout: 120000 }, async (t) => {
  g = await startGame({ level: 22, seed: 1 }, t);   // night, no spotlight
  await g.step(1);
  const s = await g.state();
  const im = decodePng(fs.readFileSync(await g.shot('ngt06-l22')));
  // Sample the foreground FoliageNight quad at (120, 482.5, 1040) and (-120, 391, 1480)
  for (const pt of [[120, 482.5, 1040], [-120, 391, 1480]]) {
    const p = project(s.player, pt, im.w, im.h);
    let maxG = 0;
    for (let dy = -12; dy <= 12; dy++) for (let dx = -12; dx <= 12; dx++) maxG = Math.max(maxG, px(im, p.x + dx, p.y + dy)[1]);
    assert.ok(maxG <= 20, `night foliage around (${pt}) must be dark silhouette, max green ${maxG}`);
  }
});

const boxStats = (im, bg, pt) => {
  let zeros = 0, maxChanged = 0;
  for (let dy = -16; dy <= 16; dy++) for (let dx = -16; dx <= 16; dx++) {
    const c = px(im, pt.x + dx, pt.y + dy), b = px(bg, pt.x + dx, pt.y + dy);
    if (c[0] === 0 && c[1] === 0 && c[2] === 0) zeros++;
    if (c[0] !== b[0] || c[1] !== b[1] || c[2] !== b[2]) maxChanged = Math.max(maxChanged, ...c);
  }
  return { zeros, maxChanged };
};

it('NGT-03 C130 flare light mask', { timeout: 120000 }, async (t) => {
  g = await startGame({ level: -1, seed: 1 }, t);
  await g.daynight(1);   // night, no spotlight
  // Aim down to -25 then up to +70.8 so the flare launches high and deploys near (0, ~2500, ~1300)
  await g.call('input', { 'game.aim_y': 239 }); await g.step(1);
  await g.call('input', { 'game.aim_y': -240 }); await g.step(1);
  await g.call('input', { 'game.flare': true }); await g.step(55);
  // Aim back down toward horizon (pitch = 0: from +70.8, dy = +354 -> oy = -240 + 354 = +114)
  await g.call('input', { 'game.aim_y': 114 }); await g.step(1);
  const fl = (await g.state({ all: true })).entities.find((e) => e.kind === 'flare');
  assert.ok(fl, 'deployed flare exists');

  const s0 = await g.state();
  const imSky = decodePng(fs.readFileSync(await g.shot('ngt03-sky')));

  // Spawn C130 offset in X and slightly above the flare (y + 50 -> wing bottom faces the flare!) within 5000 + 1270 = 6270
  const c1 = await g.spawn('c130', { x: fl.pos[0] + 1500, z: fl.pos[2] + 5700, yaw: 90, hold: true });
  await g.cheat('place', { slot: c1, x: fl.pos[0] + 1500, z: fl.pos[2] + 5700, y: fl.pos[1] + 50, yaw: 90 });
  await g.step(1);
  const im1 = decodePng(fs.readFileSync(await g.shot('ngt03-c130-in')));
  const st1 = boxStats(im1, imSky, project(s0.player, [fl.pos[0] + 1500, fl.pos[1] + 175, fl.pos[2] + 5700 - 1100], im1.w, im1.h));
  assert.ok(st1.maxChanged > 10, `C130 wingtip inside 5000+1270 must be lit, got max RGB ${st1.maxChanged}`);   /* wingtip camou texel with TxtrAdjust reads ~17 when lit vs 0 unlit */

  // Move C130 outside 5000 + 1270 = 6270 (hypot(1500, 6150) = 6330 > 6270): every changed pixel vs sky is [0,0,0]
  await g.cheat('place', { slot: c1, x: fl.pos[0] + 1500, z: fl.pos[2] + 6150, y: fl.pos[1] + 50, yaw: 90 });
  await g.step(1);
  const im2 = decodePng(fs.readFileSync(await g.shot('ngt03-c130-out')));
  const st2 = boxStats(im2, imSky, project(s0.player, [fl.pos[0] + 1500, fl.pos[1] + 175, fl.pos[2] + 6150 - 1100], im2.w, im2.h));
  assert.ok(st2.zeros > 50, `C130 silhouette must appear at tip2, got ${st2.zeros} black px`);
  assert.equal(st2.maxChanged, 0, `C130 outside 5000+1270 must be unlit, got max changed RGB ${st2.maxChanged}`);
});
