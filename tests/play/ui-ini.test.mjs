// SPEC-UI-020: the front-end ini is written when the front-end ends (quit / start of a run), not on every setting change.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { startGame, stopGame } from './lib/game.mjs';

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let g, dir, prev;
beforeEach(async (t) => {
  dir = fs.mkdtempSync(path.join(os.tmpdir(), 'obh-ini-'));
  prev = process.env.BH_CONFIG_DIR; process.env.BH_CONFIG_DIR = dir;   // the game inherits it: its obh.ini lands here, not in ~/.config
  g = await startGame({ ui: true, size: '640x480' }, t);
});
afterEach(async (t) => { await stopGame(g, t); if (prev === undefined) delete process.env.BH_CONFIG_DIR; else process.env.BH_CONFIG_DIR = prev; fs.rmSync(dir, { recursive: true, force: true }); });

it('ui-ini-at-quit', async () => {
  await g.call('pause', { on: false });
  await g.call('ui', { screen: 'audio' });
  await sleep(300);
  await g.call('mouse', { x: 300, y: 172 + 26 + 10, action: 'press' });   // MUSIC OFF row (SPEC-UI-070)
  await sleep(500);
  assert.ok(!fs.existsSync(path.join(dir, 'obh.ini')), 'a setting change must not write the ini yet');
  await g.call('quit', {}, 3000).catch(() => {});
  for (let i = 0; i < 50 && !g.exited(); i++) await sleep(100);
  const ini = fs.readFileSync(path.join(dir, 'obh.ini'), 'utf8');
  assert.match(ini, /Music=0/, 'the quit writes the changed setting');
});
