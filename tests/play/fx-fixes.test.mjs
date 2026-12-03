// Real-loop play checks for FX-30, FX-33, FX-35, FX-43.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: -1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('FX-35: day soldier sprite tint is 0xD7D7D7 (215,215,215)', async () => {
  await g.call('input', { 'game.aim_y': 60, ticks: 1 });
  await g.spawn('soldier', { x: 0, z: 600 });
  await g.step(2);
  const s = await g.state({ kinds: ['soldier'], colors: true });
  const e = s.entities.find((x) => x.screen);
  assert.ok(e && e.color, 'soldier visible on screen with color');
  await g.daynight(1); await g.step(1);
  const n = (await g.state({ kinds: ['soldier'], colors: true })).entities.find((x) => x.screen);
  const luma = (c) => 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2];
  assert.ok(n && luma(n.color) < luma(e.color), `night ${n && n.color} must be darker than day ${e.color}`);
  assert.ok(e.color.every((c) => c <= 215), `day soldier must be tinted <= 215, got ${e.color}`);
});

it('FX-30/33 + SPEC-GAME-110: a cannon shell aimed at a driving tank flies through it (hull is tested at its stale camera-space render pos)', async () => {
  await g.cheat('set_ammo', { value: 20 });
  await g.spawn('tank', { x: 0, z: 1200 });
  await g.step(2);
  await g.call('input', { game: { next_weapon: true }, ticks: 1 });
  await g.step(1);
  await g.call('input', { game: { aim_y: 72 }, ticks: 1 });   // pitch -14.4 deg: the shell crosses the hull at z=1200 in world space
  await g.step(1);
  await g.call('input', { game: { fire: true }, ticks: 2 });
  await g.step(12);
  const ev = (await g.stats()).events;
  assert.ok(!(ev.fx_debris > 0) && !(ev.snd_exfar > 0), `no kill expected: ${JSON.stringify(ev)}`);   // the kill path itself is covered by test_game (fx33_34_40, w2a_tank_pose)
  const tk = (await g.state({ kinds: ['tank'] })).entities[0];
  assert.ok(tk && tk.state !== 98, `a driving tank must not be a wreck, got ${tk && tk.state}`);
});

it('FX-43: cannon fire does not shake player.yaw and pistol emits fx_brass', async () => {
  await g.cheat('set_ammo', { value: 20 });
  const s0 = await g.state({ shake: true });
  assert.equal(typeof s0.player.yaw, 'number');
  assert.equal(typeof s0.player.shake, 'number');
  await g.call('input', { 'game.next_weapon': true, ticks: 1 });
  await g.step(1);
  await g.call('input', { 'game.fire': true, ticks: 1 });
  await g.step(1);
  const st = await g.stats();
  const s1 = await g.state({ shake: true });
  assert.equal(s1.player.weapon, 1, 'cannon selected');
  assert.equal(s1.player.shake, 0, 'cannon fire must not set the view shake (L8)');
  assert.ok(st.events.snd_cannon > 0 && st.shells < 20, `cannon must actually fire (VF-14): ${JSON.stringify(st.events)} shells ${st.shells}`);
  assert.equal(typeof s1.player.yaw, 'number');
  assert.equal(s1.player.yaw, s0.player.yaw, 'cannon fire must not apply yaw shake');
  await g.call('input', { 'game.pistol': true, ticks: 1 });
  await g.step(1);                                        /* G keeps gun_phase=2 from cannon -> advances to 3 */
  await g.call('input', { 'game.fire': true, ticks: 2 }); /* tick 1: phase 3 skips & wraps 0; tick 2: phase 0 fires */
  await g.step(2);
  const ev = (await g.stats()).events;
  assert.ok(ev.snd_pistol > 0 && ev.fx_brass > 0, `expected snd_pistol & fx_brass in ${JSON.stringify(ev)}`);
});
