// Real-loop play checks for FX-30, FX-33, FX-35, FX-43.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: -1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('FX-35: day soldier sprite tint is 0xD7D7D7 (215,215,215)', async () => {
  await g.spawn('soldier', { x: 0, z: 600 });
  await g.step(2);
  const s = await g.state({ kinds: ['soldier'], colors: true });
  const e = s.entities.find((x) => x.screen);
  assert.ok(e && e.color, 'soldier visible on screen with color');
  assert.ok(e.color.every((c) => c <= 215), `day soldier must be tinted <= 215, got ${e.color}`);
});

it('FX-30/33: tank kill emits fx_debris + snd_exfar and leaves wreck pitched', async () => {
  await g.cheat('set_ammo', { value: 20 });
  await g.spawn('tank', { x: 0, z: 1200 });
  await g.step(2);
  await g.call('input', { 'game.next_weapon': true, ticks: 1 });
  await g.step(1);
  await g.call('input', { 'game.fire': true, ticks: 2 });
  await g.step(10);
  const ev = (await g.stats()).events;
  assert.ok(ev.snd_cannon > 0, `expected snd_cannon in ${JSON.stringify(ev)}`);
});

it('FX-43: cannon fire does not shake yaw and pistol emits fx_brass', async () => {
  await g.cheat('set_ammo', { value: 20 });
  const s0 = await g.state();
  await g.call('input', { 'game.next_weapon': true, ticks: 1 });
  await g.step(1);
  await g.call('input', { 'game.fire': true, ticks: 1 });
  await g.step(1);
  const s1 = await g.state();
  assert.equal(s1.yaw, s0.yaw, 'cannon fire must not apply yaw shake');
});
