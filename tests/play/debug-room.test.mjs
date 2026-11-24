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

it('spawn works in the room and the kind can be watched through a subscription', async () => {
  const sub = await g.subscribe({ kinds: ['tank'], every: 1 });
  await g.spawn('tank', { x: 0, z: -3000 });
  await g.step(20);
  await sub.stop();
  assert.ok(sub.frames.length >= 20, `got ${sub.frames.length} pushes`);
  const last = sub.frames.at(-1);
  assert.equal(last.event, 'entities'); assert.ok(last.player && typeof last.player.yaw === 'number');
  assert.ok(last.entities.length >= 1 && last.entities.every((e) => e.kind === 'tank'));
  const ticks = sub.frames.map((f) => f.tick);
  assert.deepEqual(ticks, [...ticks].sort((a, b) => a - b)); assert.equal(new Set(ticks).size, ticks.length);
});

it('a subscription with every=5 pushes every fifth tick and stops on unsubscribe', async () => {
  const sub = await g.subscribe({ every: 5 });
  await g.step(50);
  const n = sub.frames.length; assert.ok(n >= 9 && n <= 11, `got ${n}`);
  await sub.stop(); await g.step(20);
  assert.equal(sub.frames.length, n);
});

it('set_daynight flips the flags and the drawn sky colour', async () => {
  await g.step(2);
  const day = await g.state({ colors: true });
  const view = day.view;                              // [x, y, w, h]
  assert.equal(day.daytime, true); assert.equal(view.length, 4); assert.ok(day.image_w > 0);
  await g.daynight(1); await g.step(2);
  const night = await g.state({ colors: true });
  assert.equal(night.daytime, false); assert.equal(night.spotlight, false);
  await g.daynight(2);
  assert.equal((await g.state()).spotlight, true);
  await g.daynight(0);
  assert.equal((await g.state()).daytime, true);
  await assert.rejects(g.daynight(3));
});

it('state with colors reports the screen position and the drawn colour of each unit, darker at night', async () => {
  await g.spawn('tank');   // default: 3000 in front of the gun
  await g.call('pause', { on: true });
  await g.step(3);
  const day = await g.state({ kinds: ['tank'], colors: true });
  const e = day.entities.find((x) => x.screen);
  assert.ok(e, 'the tank is on screen'); assert.equal(e.screen.length, 2); assert.equal(e.color.length, 3);
  assert.ok(e.screen[0] >= 0 && e.screen[0] < day.image_w && e.screen[1] >= 0 && e.screen[1] < day.image_h);
  await g.daynight(1); await g.step(1);
  const night = await g.state({ kinds: ['tank'], colors: true });
  const n = night.entities.find((x) => x.screen);
  assert.ok(luma(n.color) <= luma(e.color), `night ${luma(n.color)} should not be brighter than day ${luma(e.color)}`);
});

it('state without colors has no screen fields', async () => {
  await g.spawn('tank'); await g.step(2);
  const s = await g.state({ kinds: ['tank'] });
  assert.ok(s.entities.length && s.entities.every((x) => x.screen === undefined && x.color === undefined));
});
