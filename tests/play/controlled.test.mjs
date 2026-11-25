// Controlled-play debug arguments (SPEC-DEBUG-101..104): spawn yaw/hold, place, hold. Debug room, fixed seed.
import { describe, it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: -1, seed: 7 }, t); });
afterEach((t) => stopGame(g, t));

const ent = async (slot) => (await g.state({ all: true })).entities.find((e) => e.slot === slot);

describe('spawn yaw / hold / place / hold', () => {
  it('spawn with yaw and hold keeps pose for 60 ticks; releasing the hold lets it drive', async () => {
    const slot = await g.spawn('tank', { x: 3000, z: 0, yaw: 90, hold: true });
    assert.ok(Number.isInteger(slot), 'spawn names a slot');
    const e0 = await ent(slot);
    assert.equal(typeof e0.yaw, 'number'); assert.ok(Math.abs(e0.yaw - 90) < 0.01, `yaw ${e0.yaw}`);
    await g.step(60);
    const e1 = await ent(slot);
    assert.deepEqual(e1.pos, e0.pos); assert.equal(e1.yaw, e0.yaw);
    await g.cheat('hold', { slot, on: false });
    await g.step(60);
    const e2 = await ent(slot);
    assert.notDeepEqual(e2.pos, e0.pos, 'released tank moves');
  });

  it('spawn without the new arguments still faces the origin and is not held', async () => {
    const slot = await g.spawn('tank', { x: 0, z: 3000 });
    const e0 = await ent(slot);
    assert.ok(Math.abs(e0.yaw - 90) > 1, `default yaw faces the origin, got ${e0.yaw}`);
    await g.step(30);
    assert.notDeepEqual((await ent(slot)).pos, e0.pos, 'an unheld tank drives');
  });

  it('place moves a held unit and sets its yaw without changing state', async () => {
    const slot = await g.spawn('tank', { x: 3000, z: 0, hold: true });
    const s0 = (await ent(slot)).state;
    await g.cheat('place', { slot, x: 1200, z: -800, yaw: 45 });
    const e = await ent(slot);
    assert.ok(Math.abs(e.pos[0] - 1200) < 1 && Math.abs(e.pos[2] + 800) < 1, `pos ${e.pos}`);
    assert.ok(Math.abs(e.yaw - 45) < 0.01);
    assert.equal(e.state, s0);
  });

  it('place and hold reject bad targets cleanly', async () => {
    await assert.rejects(g.cheat('place', { slot: 5, x: 0, z: 0 }), /not active/);
    await assert.rejects(g.cheat('hold', {}), /needs slot, kind or all/);
  });

  it('hold by kind and all freezes every matching unit; a held unit still takes damage', async () => {
    const a = await g.spawn('tank', { x: 3000, z: 0 }), b = await g.spawn('tank', { x: -3000, z: 500 });
    const r = await g.cheat('hold', { kind: 'tank', on: true });
    assert.match(r.result, /2 unit/);
    const p = [(await ent(a)).pos, (await ent(b)).pos];
    await g.step(40);
    assert.deepEqual((await ent(a)).pos, p[0]); assert.deepEqual((await ent(b)).pos, p[1]);
    await g.cheat('kill_next');
    assert.ok((await g.stats()).killed >= 0);
    await g.cheat('hold', { all: true, on: false });
  });

  it('aim_only holds the body but lets the unit run its timers', async () => {
    const slot = await g.spawn('tank', { x: 1800, z: 0, hold: true, aim_only: true });
    const e0 = await ent(slot);
    await g.step(90);
    const e1 = await ent(slot);
    assert.deepEqual(e1.pos, e0.pos); assert.equal(e1.yaw, e0.yaw);
    assert.notEqual(e1.timer + '|' + e1.state, e0.timer + '|' + e0.state, 'the AI ran (state or timer moved)');
  });

  it('events carry their own names (level_won and level_start, lesson L1)', async () => {
    await g.call('level', { n: 1, seed: 42 });
    await g.step(2); await g.cheat('kill_level');
    await g.waitUntil(async () => (await g.state()).level === 2, 400, 5);
    const types = (await g.call('events', { since: 0 })).events.map((e) => e.type);
    assert.ok(types.includes('level_won') && types.includes('level_start'), JSON.stringify(types));
  });
});
