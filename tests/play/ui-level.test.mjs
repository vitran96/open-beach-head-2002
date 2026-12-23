// SPEC-UI-040 / UI-15: with saved progress 5 (obh.ini [PLAYER] Level=5), title PLAY, main PLAY and FILE > CONTINUE GAME start level 5,
// NEW GAME starts level 1. The original wrote BeachheadIn 5 / 5 / 1 for the same clicks; there is no level choice dialog.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { startGame, stopGame } from './lib/game.mjs';

let g, dir;
beforeEach(() => {
  dir = fs.mkdtempSync(path.join(os.tmpdir(), 'obh-lvl-'));
  fs.writeFileSync(path.join(dir, 'obh.ini'), '[PLAYER]\nLevel=5\n');
});
afterEach(async (t) => {
  await stopGame(g, t);
  fs.rmSync(dir, { recursive: true, force: true });
});

// Jump to a front-end screen, click, and return the level of the run that starts.
async function levelAfter(t, screen, x, y) {
  g = await startGame({ ui: true, size: '640x480', cfgDir: dir, saveDir: dir }, t);
  return clickRun(screen, x, y);
}
async function clickRun(screen, x, y) {
  await g.call('ui', { screen });
  await g.step(300);                                   // transitions and the pull-down fade finish (fixed 1/60 s per frame while paused)
  await g.call('mouse', { x, y, action: 'press' });
  for (let i = 0; i < 60 && (await g.state()).screen === 'menu'; i++) await g.step(5);
  const s = await g.state();
  assert.equal(s.screen, 'play', 'the run started');
  return s.level;
}

it('ui-level-title-play: title PLAY starts the saved level', async (t) => assert.equal(await levelAfter(t, 'title', 320, 440), 5));
it('ui-level-main-play: main PLAY starts the saved level', async (t) => assert.equal(await levelAfter(t, 'main', 322, 461), 5));
it('ui-level-continue: FILE > CONTINUE GAME starts the saved level', async (t) => assert.equal(await levelAfter(t, 'file', 320, 172 + 26 * 2 + 10), 5));
it('ui-level-new-game: FILE > NEW GAME starts level 1', async (t) => assert.equal(await levelAfter(t, 'file', 320, 172 + 26 * 3 + 10), 1));

// The original for the same steps: BeachheadOut "1 2", then CONTINUE writes BeachheadIn 2 (out/ref/ui15/won); without the win it stays 1 (out/ref/ui15/titleplay).
it('ui-level-won: a won level 1, then Escape: CONTINUE starts level 2', { timeout: 180000 }, async (t) => {
  fs.writeFileSync(path.join(dir, 'obh.ini'), '[PLAYER]\nLevel=1\n');
  assert.equal(await levelAfter(t, 'title', 320, 440), 1);
  await g.step(5);
  await g.cheat('kill_level');
  await g.waitUntil(async () => (await g.state()).level === 2, 900);
  await g.call('key', { key: 'ESCAPE' });
  for (let i = 0; i < 60 && (await g.state()).screen !== 'menu'; i++) await g.step(5);
  assert.equal(await clickRun('file', 320, 172 + 26 * 2 + 10), 2);
  assert.match(fs.readFileSync(path.join(dir, 'obh.ini'), 'utf8'), /^Level=2\r?$/m);   // written when the next run starts
});
