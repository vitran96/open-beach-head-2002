// Expectations taken from the native-rate playthrough videos (spec/analysis/yt-behaviour.md, ADR-0023).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
afterEach((t) => stopGame(g, t));

// The HUD bar steps seen on screen match these kill weights, so the ENEMY total of a level is their sum:
// L1 = 3 APC1 (6) + 2 cobra (10); L4 = 3 tank (10) + 3 APC1 (6) + 4 APC2 (11); L11 = 4 CH53 (6).
for (const [level, total] of [[1, 38], [4, 92], [11, 24]]) {
  it(`level ${level} starts with ENEMY ${total}`, async (t) => {
    g = await startGame({ level, seed: 42 }, t);
    const s = await g.state();
    assert.equal(s.enemy, total); assert.equal(s.enemy_total, total);
  });
}

it('the LEVEL COMPLETE banner lasts 150 ticks (the video shows 4.63..4.72 s; the rate itself is checked in debug-room.test.mjs)', async (t) => {
  g = await startGame({ level: 1, seed: 42 }, t);
  await g.step(2);
  await g.cheat('kill_level');
  await g.waitUntil(async () => (await g.state()).level === 2, 400, 5);
  const ev = (await g.call('events', { since: 0 })).events;
  const won = ev.find((e) => e.type === 'level_won'), start = ev.filter((e) => e.type === 'level_start').at(-1);
  assert.ok(won && start, 'both events seen');
  assert.ok(Math.abs(start.tick - won.tick - 150) <= 1, `banner lasted ${start.tick - won.tick} ticks`);
});
