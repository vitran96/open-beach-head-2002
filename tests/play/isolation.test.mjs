// Play tests never touch the user's real game config or saves (maintainer rule): every spawned game gets private
// BH_CONFIG_DIR / BH_SAVE_DIR temp dirs, never the caller's values, and the real ~/.config/obh and ~/.local/share/obh stay unchanged.
import { it } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { startGame, stopGame } from './lib/game.mjs';

const HOME = os.homedir();
const REAL_INI = path.join(HOME, '.config', 'obh', 'obh.ini');
const REAL_SAVE_DIR = path.join(HOME, '.local', 'share', 'obh');
const inside = (p, d) => { const r = path.relative(d, p); return r !== '' && !r.startsWith('..') && !path.isAbsolute(r); };
const mtime = (p) => { try { return fs.statSync(p).mtimeMs; } catch { return null; } };   // null: absent
const snapshot = () => [REAL_INI, REAL_SAVE_DIR, ...(fs.existsSync(REAL_SAVE_DIR) ? fs.readdirSync(REAL_SAVE_DIR).map((f) => path.join(REAL_SAVE_DIR, f)) : [])]
  .map((p) => [p, mtime(p)]);

it('isolation-env: startGame gives the game private temp config and save dirs, not the caller values', async (t) => {
  const prev = [process.env.BH_CONFIG_DIR, process.env.BH_SAVE_DIR];
  process.env.BH_CONFIG_DIR = REAL_SAVE_DIR; process.env.BH_SAVE_DIR = REAL_SAVE_DIR;   // a caller pointing at the real dirs must be overridden
  let g;
  try {
    g = await startGame({ level: 1 }, t);
    for (const d of [g.cfgDir, g.saveDir]) {
      assert.ok(inside(d, os.tmpdir()), `${d} is under the temp dir`);
      assert.ok(!inside(d, path.join(HOME, '.config')) && !inside(d, path.join(HOME, '.local')), `${d} is not a real user dir`);
    }
    if (fs.existsSync(`/proc/${g.pid}/environ`)) {   // Linux: the game's own environment
      const env = Object.fromEntries(fs.readFileSync(`/proc/${g.pid}/environ`, 'utf8').split('\0').filter(Boolean).map((kv) => [kv.slice(0, kv.indexOf('=')), kv.slice(kv.indexOf('=') + 1)]));
      assert.equal(env.BH_CONFIG_DIR, g.cfgDir, 'the game got the private config dir');
      assert.equal(env.BH_SAVE_DIR, g.saveDir, 'the game got the private save dir');
    }
  } finally {
    await stopGame(g, t);
    for (const [i, k] of ['BH_CONFIG_DIR', 'BH_SAVE_DIR'].entries()) if (prev[i] === undefined) delete process.env[k]; else process.env[k] = prev[i];
  }
});

it('isolation-real-files: one short game run leaves the real obh.ini and save dir untouched', { skip: fs.existsSync(path.join(HOME, '.config', 'obh')) || fs.existsSync(REAL_SAVE_DIR) ? false : 'no real obh config or save dir on this machine' }, async (t) => {
  const before = snapshot();
  const g = await startGame({ level: 1 }, t);
  try { await g.step(30); } finally { await stopGame(g, t); }
  assert.deepEqual(snapshot(), before, 'mtimes of the real obh.ini, save dir and saves are unchanged');
});
