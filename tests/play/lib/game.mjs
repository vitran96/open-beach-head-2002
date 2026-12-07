// Harness for the node:test play tests (SPEC-DEBUG-076..079, ADR-0019). One game per test:
//   let g; beforeEach(async (t) => { g = await startGame({ level: 1 }, t); }); afterEach((t) => stopGame(g, t));
// Run: node --test --test-concurrency=1 tests/play/   (outside `nix develop`, needs out/assets and a display)
import fs from 'node:fs';
import path from 'node:path';
import { launch, root } from '../../../scripts/ctl-client.mjs';

const R = (p) => path.resolve(root, p);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const run = new Date().toISOString().replace(/[-:]/g, '').replace('T', '-').slice(0, 15);   // one id per test process (file)
const safe = (s) => s.replace(/[^\w.-]/g, '_');   // socket paths stay short: sun_path holds 107 bytes, test names do not

// cfgDir/saveDir: the game's BH_CONFIG_DIR / BH_SAVE_DIR; default is a fresh private temp dir each (never the user's).
export async function startGame({ level = 1, seed = 42, size, ui = false, cfgDir, saveDir } = {}, t) {
  const name = safe(t?.name || `game-${process.pid}`), dir = `out/play/${run}/${name}`;
  const sockRel = `out/ctl/t-${process.pid}-${safe(name).slice(0, 24)}.sock`;
  const raw = await launch({ level, seed, ui, size, sock: sockRel, logFile: `${dir}/game.log`, cfgDir, saveDir });
  const g = { ...raw, name, dir, level, seed, run, sock: R(sockRel) };
  g.call = async (cmd, args = {}, timeout) => {
    const r = await raw.call(cmd, args, timeout);
    if (!r.ok) throw new Error(`${cmd} failed: ${r.error}`);
    return r;
  };
  g.step = (n = 1) => g.call('step', { n });
  g.state = (args = {}) => g.call('state', args);
  g.stats = () => g.call('stats');
  // Entity pushes (SPEC-DEBUG-082): subscribe({kinds, every}) -> { frames, stop(), off() }; frames fills as ticks run.
  // stop() sends `unsubscribe` but keeps listening, so a game that went on pushing would show in frames; off() ends the listener.
  g.subscribe = async (args = {}) => {
    const frames = [], off = raw.onPush((m) => frames.push(m));
    await g.call('subscribe', args);
    return { frames, off, stop: () => g.call('unsubscribe') };
  };
  g.daynight = (v) => g.cheat('set_daynight', { value: v });   // 0 day, 1 night, 2 night + searchlight
  g.cheat = (action, args = {}) => g.call('cheat', { action, ...args });
  g.spawn = async (kind, args = {}) => +(/slot (\d+)/.exec((await g.cheat('spawn', { kind, ...args })).result)?.[1] ?? NaN);   // the slot; NaN when the reply names none
  // Step `every` ticks until pred() (sync or async) is true; throw after maxTicks.
  g.waitUntil = async (pred, maxTicks = 600, every = 10) => {
    for (let waited = 0; ; waited += every) {
      if (await pred()) return waited;
      if (waited >= maxTicks) throw new Error(`waitUntil not true after ${maxTicks} ticks`);
      await g.step(every);
    }
  };
  g.shot = async (n) => { const p = `${dir}/${n}.png`; await g.call('screenshot', { path: p }); return p; };
  g.record = async (n, fn, every = 1) => {                          // frames in out/rec/<run>/<test>/<n>/, one per drawn frame
    const d = `out/rec/${run}/${name}/${n}`;
    await g.call('record_start', { dir: d, every });
    try { await fn(); } finally { try { await g.call('record_stop'); } catch {} }
    return d;
  };
  g.exportLog = async (n = 'game', last = 600) => { const p = `out/logs/${run}/${name}-${n}.jsonl`; await g.call('log_export', { path: p, last }); return p; };
  try {
    const h = await g.call('hello');
    if (!h.ok) throw new Error('no hello reply');
    if (!(await g.call('pause', { on: true })).paused) throw new Error('game is not paused');
    if (!ui) await g.call('level', { n: level, seed });             // tick 0 at this level and seed
  } catch (e) { await stopGame(g); throw e; }
  return g;
}

// Ends the game; with the test context `t` and a failed test, first writes out/logs/<run>/<test>-fail/ (SPEC-DEBUG-079).
export async function stopGame(g, t) {
  if (!g) return;
  if (t && t.passed === false) {
    const dir = `out/logs/${g.run}/${g.name}-fail`; fs.mkdirSync(R(dir), { recursive: true });
    fs.writeFileSync(R(`${dir}/seed.txt`), `level ${g.level} seed ${g.seed}\n`);
    for (const [cmd, a] of [['log_export', { path: `${dir}/game.jsonl`, last: 600 }], ['dump', { path: `${dir}/state.json` }], ['screenshot', { path: `${dir}/last.png` }]]) {
      try { await g.call(cmd, a, 10000); } catch {}
    }
    try { fs.copyFileSync(R(`${g.dir}/game.log`), R(`${dir}/game.log`)); } catch {}
  }
  try { await g.call('quit', {}, 3000); } catch {}
  for (let i = 0; i < 50 && !g.exited(); i++) await sleep(100);     // 5 s to exit by itself
  g.kill(); g.close();
  fs.rmSync(g.sock, { force: true });
}
