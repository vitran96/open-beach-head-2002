// SPEC-UI-040 / UI-15: with saved progress 5 (obh.ini [PLAYER] Level=5), title PLAY, main PLAY and FILE > CONTINUE GAME start level 5,
// NEW GAME starts level 1. The original wrote BeachheadIn 5 / 5 / 1 for the same clicks; there is no level choice dialog.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { startGame, stopGame } from './lib/game.mjs';

let g, dir, prevEnv;
beforeEach(() => {
  dir = fs.mkdtempSync(path.join(os.tmpdir(), 'obh-lvl-'));
  prevEnv = [process.env.BH_CONFIG_DIR, process.env.BH_SAVE_DIR];
  process.env.BH_CONFIG_DIR = process.env.BH_SAVE_DIR = dir;
  fs.writeFileSync(path.join(dir, 'obh.ini'), '[PLAYER]\nLevel=5\n');
});
afterEach(async (t) => {
  await stopGame(g, t);
  for (const [i, k] of ['BH_CONFIG_DIR', 'BH_SAVE_DIR'].entries()) if (prevEnv[i] === undefined) delete process.env[k]; else process.env[k] = prevEnv[i];
  fs.rmSync(dir, { recursive: true, force: true });
});

// Jump to a front-end screen, click, and return the level of the run that starts.
async function levelAfter(t, screen, x, y) {
  g = await startGame({ ui: true, size: '640x480' }, t);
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
