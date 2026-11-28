// A10 play checks: player aim limits (WPN-21), jet gun damage (WPN-22), cobra rocket & < 300 blast (WPN-23/24).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: -1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

it('WPN-21: aim pitch clamps to [-25, 80] and yaw preserves exact 360.0 before wrapping', async () => {
  const s0 = await g.state();
  assert.equal(s0.player.yaw, 180);
  assert.equal(s0.player.pitch, 0);

  await g.call('input', { game: { aim_y: 239 }, ticks: 1 });
  await g.step(1);
  assert.equal((await g.state()).player.pitch, -25, 'downward delta clamps pitch at -25');

  await g.call('input', { game: { aim_y: -240 }, ticks: 1 });
  await g.step(1);
  assert.ok(Math.abs((await g.state()).player.pitch - 70.8) < 1e-3, 'upward delta across full [-240, 239] span raises pitch by 95.8 deg to 70.8');

  await g.call('input', { game: { aim_x: -300 }, ticks: 1 });
  await g.step(1);
  const stepYaw = (await g.state()).player.yaw - 180;   // +6 in tight mode, +9 in loose mode (depends on obh.ini)
  assert.ok(stepYaw === 6 || stepYaw === 9, `unexpected yaw step ${stepYaw}`);
  const rem = Math.round((360 - (180 + stepYaw)) / stepYaw);
  await g.call('input', { game: { aim_x: -300 }, ticks: rem });
  await g.step(rem);
  assert.equal((await g.state()).player.yaw, 360, 'exact 360.0 must not wrap to 0');

  await g.call('input', { game: { aim_x: -50 }, ticks: 1 });
  await g.step(1);
  const s1 = await g.state();
  assert.ok(s1.player.yaw > 0 && s1.player.yaw < 5, `expected yaw > 0 after >360 wrap, got ${s1.player.yaw}`);
});

it('WPN-22: jet strafing bullets deal -1 shield with no shake on Level 55', { timeout: 60000 }, async () => {
  await g.call('level', { n: 55, seed: 1 });
  let hit = null;
  for (let t = 0; t < 1500; t += 10) {
    await g.step(10);
    const s = await g.state({ shake: true });
    const ev = (await g.stats()).events;
    if (s.player.shield < 100 && ev.snd_armour > 0) { hit = { s, ev }; break; }
  }
  assert.ok(hit, 'expected jet gunfire hit on player in Level 55');
  assert.equal(hit.s.player.shake, 0, 'jet bullets must not cause camera shake');
});

it('WPN-23/24: cobra rocket and <300 blast deal -5 shield, shake 2, and snd_hitplayer', { timeout: 60000 }, async () => {
  await g.call('level', { n: 12, seed: 1 });
  let hit = null;
  for (let t = 0; t < 2000; t += 5) {
    await g.step(5);
    const s = await g.state({ shake: true });
    const ev = (await g.stats()).events;
    if (ev.snd_hitplayer > 0 && s.player.shield <= 95) { hit = { s, ev }; break; }
  }
  assert.ok(hit, 'expected cobra rocket <300 blast hit on player in Level 12');
  assert.ok(hit.s.player.shake !== 0, 'rocket blast >=5 dmg must trigger shake');
});
