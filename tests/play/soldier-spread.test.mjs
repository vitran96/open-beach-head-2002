// SPEC-GAME-083/087: a squad from one APC spreads out sideways: mean lateral SD over seeds 1..10 > 150 (a column gives < 30).
// Debug room (no level units): level 1 cobras now fire rockets whose blasts kill squad soldiers (wave S1, SPEC-GAME-095), which is not what this test measures.
// One game for all ten seeds (a restart via `level` per seed): ten 10 s game starts would add nothing, the `level` command resets the sim.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: -1, seed: 1 }, t); });
afterEach((t) => stopGame(g, t));

const sd = (v) => { const m = v.reduce((a, b) => a + b, 0) / v.length; return Math.sqrt(v.reduce((a, b) => a + (b - m) ** 2, 0) / v.length); };

it('soldier-spread', { timeout: 900000 }, async () => {
  const sds = [];
  for (let seed = 1; seed <= 10; seed++) {
    await g.call('level', { n: -1, seed });
    await g.call('pause', { on: true });
    await g.cheat('invulnerable', { on: true });
    const slot = await g.spawn('apc1', { x: 0, z: 5000 });
    const apcNow = async () => (await g.state({ kinds: ['apc1'] })).entities.find((e) => e.slot === slot);
    await g.waitUntil(async () => (await apcNow()).state >= 8, 1600, 4);   // APC state 8 = unloaded, waiting
    const apc = await apcNow();
    // seed 1 is recorded for review (frames in out/rec); a recording grabs one frame per step call
    if (seed === 1) await g.record('1', async () => { for (let i = 0; i < 68; i++) await g.step(4); });
    else await g.step(72 + 200);                                      // last landing + 200
    const ss = (await g.state({ kinds: ['soldier'] })).entities.filter((e) => e.parent === slot);
    assert(ss.length >= 3, `seed ${seed}: only ${ss.length} soldiers of the squad survive`);
    const l = Math.hypot(apc.pos[0], apc.pos[2]), ux = apc.pos[0] / l, uz = apc.pos[2] / l;
    sds.push(sd(ss.map((e) => e.pos[0] * uz - e.pos[2] * ux)));       // offset perpendicular to the gun-APC line
  }
  const mean = sds.reduce((a, b) => a + b, 0) / sds.length;
  console.log(`lateral SD per seed: ${sds.map((v) => v.toFixed(0)).join(' ')}; mean ${mean.toFixed(0)}`);
  assert(mean > 150, `mean lateral SD ${mean.toFixed(0)} <= 150`);
});
