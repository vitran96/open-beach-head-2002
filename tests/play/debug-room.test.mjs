// Debug room (level -1), day/night switch, entity subscription and on-screen colours (SPEC-DEBUG-080..084).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: -1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

const luma = (c) => 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2];

it('level -1 is an empty room that is never won or lost by ammo', async () => {
  const s = await g.state();
  assert.equal(s.level, -1); assert.equal(s.enemy_total, 0); assert.equal(s.entities.length, 0);
  await g.step(400);                                  // a normal empty level would be won after 1 tick
  const t = await g.state();
  assert.equal(t.game_state, 0); assert.equal(t.screen, 'play'); assert.equal(t.daytime, true);
  await g.cheat('set_ammo', { value: 0 }); await g.step(400);
  assert.equal((await g.state()).game_state, 0);
});

it('a subscription pushes every tick, in order, and only for the asked kinds', async () => {
  await g.spawn('tank'); await g.spawn('apc1');
  assert.deepEqual([...new Set((await g.state()).entities.map((e) => e.kind))].sort(), ['apc1', 'tank']);   // both exist, so the filter has work to do
  const sub = await g.subscribe({ kinds: ['tank'], every: 1 });
  await g.step(20);
  await sub.stop(); sub.off();
  assert.equal(sub.frames.length, 20);
  for (const f of sub.frames) {
    assert.equal(f.event, 'entities'); assert.ok(typeof f.player.yaw === 'number' && Array.isArray(f.events));
    assert.ok(f.entities.length >= 1 && f.entities.every((e) => e.kind === 'tank'), 'only tanks');
  }
  const ticks = sub.frames.map((f) => f.tick);
  ticks.forEach((t, i) => i && assert.equal(t - ticks[i - 1], 1, `gap before tick ${t}`));
});

it('every=5 pushes ticks that are multiples of 5, and nothing arrives after unsubscribe', async () => {
  const sub = await g.subscribe({ every: 5 });
  await g.step(50);
  const ticks = sub.frames.map((f) => f.tick);
  assert.equal(ticks.length, 10); assert.ok(ticks.every((t) => t % 5 === 0));
  ticks.forEach((t, i) => i && assert.equal(t - ticks[i - 1], 5));
  await sub.stop(); await g.step(20);               // the listener is still attached: any push would land in frames
  assert.equal(sub.frames.length, 10); sub.off();
});

it('a new client does not inherit the last client\'s subscription', async () => {
  await g.subscribe({ every: 1 });
  g.close();                                          // client gone without unsubscribe
  const { connect } = await import('../../scripts/ctl-client.mjs');
  let c;                                              // the game serves one client: it says busy until it has seen the first one go
  for (let i = 0; i < 50 && !c; i++) { try { const x = await connect(g.sock); await x.call('hello', {}, 2000); c = x; } catch { await new Promise((r) => setTimeout(r, 200)); } }
  assert.ok(c, 'second client connected'); let pushes = 0; c.onPush(() => pushes++);
  await c.call('step', { n: 5 });
  assert.equal(pushes, 0); await c.call('quit').catch(() => {}); c.close();
});

it('set_daynight flips daytime and spotlight; other values are refused', async () => {
  assert.equal((await g.state()).daytime, true);
  await g.daynight(1);
  let s = await g.state(); assert.equal(s.daytime, false); assert.equal(s.spotlight, false);
  await g.daynight(2); assert.equal((await g.state()).spotlight, true);
  await g.daynight(0); s = await g.state(); assert.equal(s.daytime, true); assert.equal(s.spotlight, false);
  await assert.rejects(g.daynight(3));
});

it('the room starts with full ammo, can be entered from another level and has no end', async () => {
  let p = (await g.state()).player;
  assert.deepEqual([p.bullets, p.shells, p.missiles, p.flares], [500, 20, 20, 20]);
  await assert.rejects(g.cheat('level_skip'));
  await g.call('level', { n: 1 }); assert.equal((await g.state()).level, 1);
  await g.call('level', { n: -1 }); assert.equal((await g.state()).level, -1);
  await g.call('level', { n: 2 });
  await g.cheat('level_set', { value: -1 }); assert.equal((await g.state()).level, -1);
  await g.cheat('set_shield', { value: 0 });          // only losing the shield ends the room
  await g.waitUntil(async () => (await g.state()).screen === 'menu', 400, 10);
});

it('state with colors: screen position and drawn colour of a unit on screen, darker at night', async () => {
  await g.spawn('tank');                              // default: 3000 in front of the gun
  await g.step(3);
  const day = await g.state({ kinds: ['tank'], colors: true });
  const e = day.entities.find((x) => x.screen);
  assert.ok(e, 'the tank is on screen'); assert.equal(e.color.length, 3);
  assert.ok(e.screen[0] >= 0 && e.screen[0] < day.image_w && e.screen[1] >= 0 && e.screen[1] < day.image_h);
  await g.daynight(1); await g.step(1);
  const n = (await g.state({ kinds: ['tank'], colors: true })).entities.find((x) => x.screen);
  assert.ok(n && luma(n.color) < luma(e.color), `night ${n && luma(n.color)} must be darker than day ${luma(e.color)}`);
});

it('the colour reported is the pixel of a screenshot in the same state', async () => {
  const { decodePng } = await import('../../scripts/png.mjs'); const fs = await import('node:fs');
  await g.spawn('tank'); await g.step(3);
  const s = await g.state({ kinds: ['tank'], colors: true });
  const e = s.entities.find((x) => x.screen); assert.ok(e);
  const im = decodePng(fs.readFileSync(await g.shot('same-state')));
  const i = (e.screen[1] * im.w + e.screen[0]) * im.bpp;
  assert.deepEqual([...im.data.subarray(i, i + 3)], e.color);
});

it('an entity behind the camera has no screen position or colour', async () => {
  await g.spawn('tank', { x: 0, z: -3000 });          // the gun looks toward +z at the start
  await g.step(2);
  const e = (await g.state({ kinds: ['tank'], colors: true })).entities[0];
  assert.ok(e && e.screen === undefined && e.color === undefined);
});

it('at 1x the game runs 32 ticks per second (150 ticks in about 4.69 s)', async () => {
  await g.step(2);
  await g.call('pause', { on: false });
  const t0 = (await g.state()).tick, w0 = Date.now(); let t;
  do { t = (await g.state()).tick; } while (t - t0 < 150);
  const sec = (Date.now() - w0) / 1000, rate = (t - t0) / sec;
  await g.call('pause', { on: true });
  assert.ok(rate > 30.5 && rate < 33.5, `${rate.toFixed(2)} ticks/s`);
});

it('state without colors has no screen fields', async () => {
  await g.spawn('tank'); await g.step(2);
  const s = await g.state({ kinds: ['tank'] });
  assert.ok(s.entities.length && s.entities.every((x) => x.screen === undefined && x.color === undefined));
});
