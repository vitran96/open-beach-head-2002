#!/usr/bin/env node
// Record per-tick state & rng from our port (out/build/obh) via --control (FT-08/30/31).
import path from 'node:path';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { launch } from '../../scripts/ctl-client.mjs';
import { randPerTick } from './metrics/rand.mjs';
import { KEY_TO_CTL } from './input.mjs';

const OURS_KEYS = new Set(['next_weapon', 'missile', 'flare', 'bomber', 'pistol', 'pause']);   // ctl one-shot edges; pause toggles game_step's early return (ticks hold); sound/cheat keys are not scripted on our side

// Which level file a side loads: path + sha256 of its text (L9/VL-03). Both sides must report the same sha.
export function levelHeader(dir, level) {
  const file = path.resolve(dir, `Level_${level}`);
  return { level, file, sha256: createHash('sha256').update(readFileSync(file)).digest('hex') };
}

let launchSeq = 0;

export async function recordOurs({ level, seed = 1, ticks = 300, assetDir = 'out/wine/game/BH2Game', outDir, input }) {
  const header = levelHeader(assetDir, level);   // read before launch: this is the text the game loads from BH_ASSET_DIR
  const spec = typeof input === 'string' ? JSON.parse(readFileSync(input, 'utf8')) : input;
  const byTick = new Map();
  for (const ev of spec?.events ?? []) {
    const k = ev.tick | 0;
    if (!byTick.has(k)) byTick.set(k, []);
    byTick.get(k).push(ev);
    // hold: N = ours unpauses N ticks later (ticks hold meanwhile); the original unpauses by wall clock (probe.c INPUT_HOLD)
    if (ev.hold !== undefined) {
      if (!byTick.has(k + ev.hold)) byTick.set(k + ev.hold, []);
      byTick.get(k + ev.hold).push({ tick: k + ev.hold, key: ev.key });
    }
  }
  const aimAt = (t) => {   // cursor offset of row t: the probe reads it afresh every row, so it returns to 0 when no event covers the row
    let a = { dx: 0, dy: 0 };
    for (const ev of spec?.events ?? []) if ((ev.dx !== undefined || ev.dy !== undefined) && t >= (ev.tick | 0) && t < (ev.tick | 0) + (ev.duration ?? 1)) a = { dx: ev.dx ?? 0, dy: ev.dy ?? 0 };
    return a;
  };
  let aim = { dx: 0, dy: 0 };
  const prevAsset = process.env.BH_ASSET_DIR;
  process.env.BH_ASSET_DIR = path.resolve(assetDir);
  const tag = `ours-${process.pid}-${Date.now()}-${++launchSeq}`;
  const g = await launch({ level, seed, sock: `out/ctl/${tag}.sock`, logFile: `out/trace/${tag}.log` });
  if (prevAsset === undefined) delete process.env.BH_ASSET_DIR;
  else process.env.BH_ASSET_DIR = prevAsset;

  const trace = [];
  let events;
  try {
    await g.call('hello');
    await g.call('pause', { on: true });
    await g.call('seed', { seed });
    await g.call('level', { n: level });
    // Commands are queued a batch ahead (the game runs them strictly in order): waiting for each reply cost two idle frames per tick.
    let queue = [];
    const send = (cmd, args) => { const p = g.call(cmd, args); p.catch(() => {}); queue.push(p); return p; };
    const states = [];
    for (let t = 0; t < ticks; t++) {
      if (t > 0) {
        // BH2I row N is consumed by the frame that yields record N (probe.c); row 0 has no step before record 0, so it joins t=1.
        for (const ev of [...(t === 1 ? byTick.get(0) ?? [] : []), ...(byTick.get(t) ?? [])]) {
          const args = {};
          if (ev.lbutton !== undefined) { args['game.fire'] = Boolean(ev.lbutton); args.ticks = ev.duration ?? 1; }
          const kn = ev.key !== undefined ? KEY_TO_CTL[typeof ev.key === 'number' ? String.fromCharCode(ev.key) : ev.key] : undefined;
          if (OURS_KEYS.has(kn)) args[`game.${kn}`] = true;
          if (Object.keys(args).length) send('input', args);
        }
        const want = aimAt(t);
        if (want.dx !== aim.dx || want.dy !== aim.dy) { aim = want; send('input', { 'game.aim_x': aim.dx, 'game.aim_y': aim.dy }); }
        send('step', { n: 1 });   /* t=0 matches BH2.exe pre-0x4050F1 snapshot */
      }
      states.push(send('state'));
      if (queue.length >= 40 || t === ticks - 1) { await Promise.all(queue); queue = []; }
    }
    for (const [t, p] of states.entries()) {
      const st = await p;
      trace.push({ tick: st.tick, rng: st.rng >>> 0, enemy: st.enemy, countdown: st.countdown, spotlight: st.spot_on, shield: st.player?.shield, entities: st.entities ?? [], ...(spec ? { player: st.player } : {}) });
      if (t === 1) header.t1 = { daytime: st.daytime, spotlight: st.spotlight, enemy: st.enemy, enemy_total: st.enemy_total };
    }
    if (spec) events = (await g.call('events', { since: 0 })).events ?? [];
    await g.call('quit').catch(() => {});
  } finally {
    g.close();
    g.kill();
  }
  const rand = randPerTick(trace.map((x) => x.rng));
  if (outDir) {   // header beside the trace
    mkdirSync(outDir, { recursive: true });
    writeFileSync(path.join(outDir, 'ours.json'), JSON.stringify({ header, seed, rng: trace.map((x) => x.rng), trace, ...(events ? { events } : {}) }));
  }
  return { level, seed, ticks: trace.length, trace, rand, header, ...(events ? { events } : {}) };
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const level = Number(process.argv[2] ?? 1), seed = Number(process.argv[3] ?? 1), ticks = Number(process.argv[4] ?? 60);
  const input = process.argv[5] || undefined, outDir = process.argv[6];
  const out = await recordOurs({ level, seed, ticks, input, outDir });
  console.log(JSON.stringify({ level: out.level, seed: out.seed, ticks: out.ticks, sample: out.rand.slice(0, 10), ...(out.events ? { events: out.events.length } : {}) }, null, 2));
}
