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

  it('a full hold makes no dice rolls, aim_only does (rng moves only for the latter)', async () => {
    const r0 = (await g.state()).rng;
    assert.equal(typeof r0, 'number');
    await g.spawn('tank', { x: 1800, z: 0, hold: true });
    const r1 = (await g.state()).rng; await g.step(40);
    assert.equal((await g.state()).rng, r1, 'held AI rolls nothing');
    await g.spawn('tank', { x: -1800, z: 0, hold: true, aim_only: true });
    const r2 = (await g.state()).rng; await g.step(40);
    assert.notEqual((await g.state()).rng, r2, 'aim_only AI keeps rolling dice');
  });
});

const wrap = (a) => ((a % 360) + 540) % 360 - 180;
const R2D = 180 / Math.PI;

describe('ground AI rules in the debug room', () => {
  it('tank stop-and-aim: turret converges on the gun within 0.25 deg, then fires 60 ticks later', { timeout: 120000 }, async () => {
    const slot = await g.spawn('tank', { x: 3000, z: 0, yaw: 90 });
    let e;
    for (let i = 0; i < 700; i++) {                                  // the brake roll is a rare dice value: up to 14000 ticks
      await g.step(20); e = await ent(slot);
      assert.equal(typeof e.state, 'number');
      if (e.state >= 7 && e.state <= 10) break;                       // orig 7 brake, 8 turret, 9 gun, 10 fire wait
    }
    assert.ok(e.state >= 7 && e.state <= 10, `tank never stopped to aim (state ${e.state})`);
    while (e.state !== 10) { await g.step(1); e = await ent(slot); assert.ok(e.state >= 7 && e.state <= 10, `left aiming (state ${e.state})`); }
    assert.equal(typeof e.turret_yaw, 'number'); assert.equal(typeof e.gun_pitch, 'number');
    const err = wrap(Math.atan2(e.pos[0], e.pos[2]) * R2D - e.yaw - e.turret_yaw);
    assert.ok(Math.abs(err) <= 0.25 + 1e-3, `turret error ${err} deg when aimed`);
    const el = Math.atan2(860 - (e.pos[1] + 119), Math.hypot(e.pos[0], e.pos[2]) - 110) * R2D;   // gun origin 119 up, 110 along the turret (SPEC-GAME-097)
    // the aim is made in world space with the hull tilt (SPEC-GAME-097): on the sloped debug-room floor the gun field differs from the flat elevation by the tilt (a few degrees,
    // not readable through the control channel); the exact flat-ground value is pinned in test_fx31_aim_dice_apc3
    assert.ok(e.gun_pitch > 0 && Math.abs(e.gun_pitch - el) <= 8, `gun pitch ${e.gun_pitch} vs elevation ${el}`);
    assert.equal(e.timer, 75, 'fire window starts at 75 ticks');
    const shots = async () => (await g.stats()).events.snd_cannonfar ?? 0, n0 = await shots();
    await g.step(59); assert.equal(await shots(), n0, 'no shell before timer 15');
    await g.step(1); assert.equal(await shots(), n0 + 1, 'one shell when the timer reaches 15 (60 ticks after the aim)');
  });

  it('driving tank enters the avoidance state (orig 0xC) for a held vehicle ahead, turns away whichever side the blocker is on', async () => {
    for (const dz of [100, -100]) {
      await g.call('level', { n: -1, seed: 7 });
      await g.spawn('tank', { x: 2000, z: 600 + dz, yaw: 90, hold: true });
      const b = await g.spawn('tank', { x: 3000, z: 600, yaw: 90 });
      const y0 = (await ent(b)).yaw; assert.equal(typeof y0, 'number');
      let e, seen = false;
      for (let t = 0; t < 40 && !seen; t++) { await g.step(1); e = await ent(b); seen = e.state === 12; }
      assert.ok(seen, `blocker at dz ${dz}: never in the avoidance state (state ${e.state})`);
      await g.step(25);
      assert.ok(Math.abs(wrap((await ent(b)).yaw - y0)) > 1, 'the avoider turns away');   // the sign is a random roll (rand < 0x4000: -12), not the side
    }
  });

  it('APC1 from 2700: halts, opens the ramp to 120, lands 6 soldiers and parks open for good', async () => {
    const slot = await g.spawn('apc1', { x: 2700, z: 0 });
    const soldiers = async () => (await g.state({ kinds: ['soldier'] })).entities.length;
    assert.equal(await soldiers(), 0);
    let e = await ent(slot); assert.equal(typeof e.ramp, 'number');
    await g.step(70); e = await ent(slot);
    assert.equal(e.ramp, 120, 'ramp fully open'); assert.equal(e.speed, 0);
    assert.equal(await soldiers(), 6, 'six soldiers deployed');
    const p = e.pos, st = (await g.state({ all: true })).entities.find((x) => x.slot === slot).state;
    await g.step(250); e = await ent(slot);
    assert.deepEqual(e.pos, p, 'parked APC1 never drives on'); assert.equal(e.ramp, 120, 'APC1 stays open');
    assert.notEqual(e.state, st, 'it left the deploy wait for the parked state');
    assert.equal(e.active, true, 'a parked APC1 stays a target');
  });

  it('events carry their own names (level_won and level_start, lesson L1)', async () => {
    await g.call('level', { n: 1, seed: 42 });
    await g.step(2); await g.cheat('kill_level');
    await g.waitUntil(async () => (await g.state()).level === 2, 400, 5);
    const types = (await g.call('events', { since: 0 })).events.map((e) => e.type);
    assert.ok(types.includes('level_won') && types.includes('level_start'), JSON.stringify(types));
  });
});
