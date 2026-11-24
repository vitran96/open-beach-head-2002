// SPEC-GAME-061 (FX-01): Esc reaches the front-end while playing, while P-paused and during the GAME OVER countdown; P toggles pause.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));

const screen = async () => (await g.state()).screen;

it('P toggles the pause state', async () => {
  await g.step(3);
  assert.equal(await screen(), 'play');
  await g.call('key', { key: 'P' }); await g.step(2);
  assert.equal(await screen(), 'pause');
  await g.call('key', { key: 'P' }); await g.step(2);
  assert.equal(await screen(), 'play');
});

it('Esc while P-paused leaves play', async () => {
  await g.step(3);
  await g.call('key', { key: 'P' }); await g.step(2);
  assert.equal(await screen(), 'pause');
  await g.call('key', { key: 'ESCAPE' }); await g.step(3);
  assert.equal(await screen(), 'menu');
});

it('Esc during the GAME OVER countdown leaves play at once', async () => {
  await g.step(3);
  await g.cheat('force_game_over'); await g.step(5);
  const s = await g.state();
  assert.ok(s.countdown > 0, `countdown running, got ${s.countdown}`);
  await g.call('key', { key: 'ESCAPE' }); await g.step(3);
  assert.equal(await screen(), 'menu');
});

it('GAME OVER countdown ends in the front-end by itself (SPEC-UI-088)', async () => {
  await g.step(3);
  await g.cheat('force_game_over'); await g.step(5);
  assert.equal(await screen(), 'play');          // world keeps running during the countdown
  await g.step(200);
  assert.equal(await screen(), 'menu');
  const shot = await g.shot('after-game-over');
  assert.ok(shot);
});
