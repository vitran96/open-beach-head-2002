#!/usr/bin/env node
// Tune a SHOT_AIM table (scripts/trace/scenarios.mjs, scenario tank-shot) for one seed on OUR port, closed loop.
//   SEED=3 KS=150000,170000 node tools/trace/p9/aimtune.mjs   -> one line per K: kill tick (enemy 0) and the table as JSON
//   --kind jet: tunes a missile on the jet-long level (89) instead: tracks the jet, presses 'm' at FIRE (env, default 0 = none), TICKS (default 1500).
//     Choose FIRE from an ours run of jet-long (the jet altitude below 300); pitch uses DY (constant) or K as for the tank.
//   --kind cobra | ch53: tunes a heli aim table for scenarios cobra-down (91) / ch53-down (90) (1500 ticks); FIRE = lbutton tick, DUR = duration (default 10).
//     Paste the printed table into COBRA_AIM / CH53_AIM in scripts/trace/scenarios.mjs. Same closed loop as the tank; K is not used with DY set.
//   --kind soldier [--scenario ch53-rul09]: tracks a landed soldier (state >= 2, not exiting/dying/blasted/burning) for ch53-rul09; FIRE/DUR fire MG.
//   --kind crate [--scenario crate-ring|wpn-cap|rul13]: tracks active crates (or SCENARIO env) and prints each crate's tBirth..tEnd and start/end position.
// Facts measured on the port: yaw step per tick = -sign(dx)*dx^2/10000 (dx 320 acts as -320), pitch = -0.2*dy (a position, not a rate),
// yaw = 360 - atan2(x, -z) deg at the tank, pitch needed ~ K/horizontal distance (shell drop; K ~ 1.7e5..1.9e5 on seeds 1, 2).
// Block of 6 ticks like the shipped tables. The level file must already be out/trace/s1-scen/Level_81 (compare.mjs writes it).
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { helpOnly } from '../../../scripts/lib.mjs';
import { launch } from '../../../scripts/ctl-client.mjs';
import fs from 'node:fs';
import { dropStubs } from '../../../scripts/trace/run-ours.mjs';
import { shotInput, SCENARIOS } from '../../../scripts/trace/scenarios.mjs';
import { KEY_TO_CTL } from '../input.mjs';

export function stageLevel(dir, level, text) {
  fs.mkdirSync(dir, { recursive: true });
  dropStubs(dir);
  const lp = path.join(dir, `Level_${level}`);
  fs.rmSync(lp, { force: true });   // a symlink here is the shipped level: writing through it overwrote out/wine/game Level_77 (2026-12-08)
  fs.writeFileSync(lp, text);
}

export function resolveScenario(kind, argv = process.argv, env = process.env) {
  const idx = argv.indexOf('--scenario');
  if (idx >= 0 && argv[idx + 1] === undefined) throw new Error('missing value for --scenario');
  const name = (idx >= 0 ? argv[idx + 1] : null) ?? env.SCENARIO ?? { jet: 'jet-long', cobra: 'cobra-down', ch53: 'ch53-down', crate: 'crate-ring', soldier: 'ch53-rul09' }[kind] ?? null;
  if (name && !SCENARIOS[name]) throw new Error(`unknown scenario ${name}`);
  return name ? SCENARIOS[name] : null;
}

const isLandedSoldier = (x) => x.active && x.state >= 2 && x.state !== 7 && x.state !== 8 && x.state !== 9 && x.state !== 18;

async function main() {
  helpOnly(import.meta.url);
  const seed = +(process.env.SEED ?? 1), Ks = (process.env.KS ?? '180000').split(',').map(Number);
const kind = process.argv.includes('--kind') ? process.argv[process.argv.indexOf('--kind') + 1] : 'tank';
const JET = kind === 'jet';
const scen = resolveScenario(kind);   // --scenario / SCENARIO env, else kind default
const TRACK = kind;   // entity kind tracked
// Heli / crate / soldier: pitch needed = atan2(target y - PY, horizontal distance); dy = -5 * pitch in degrees (pitch = -0.2*dy on the port).
// PY (player altitude, default 800 = GAME_PLAYER_Y) is overridable via PY env (tank uses K/dist instead of aimDy).
const PY = process.env.PY ? +process.env.PY : 800;
const aimDy = (x, y, z) => Math.max(-80, Math.min(80, Math.round(-5 * Math.atan2(y - PY, Math.hypot(x, z)) * 180 / Math.PI)));
const fire = process.env.FIRE ? +process.env.FIRE : null, dur = +(process.env.DUR ?? 10);
const level = scen ? scen.levelNo : 81, ticks = +(process.env.TICKS ?? scen?.ticks ?? 450);
const ev = (JET || process.env.MISSILE) ? (fire ? [{ tick: fire, key: 'm' }] : []) : scen ? (fire ? [{ tick: fire, lbutton: 1, duration: dur }] : []) : shotInput(seed, []).events.filter((e) => e.dx === undefined);
  if (scen) stageLevel(path.resolve('out/trace/scenarios'), level, scen.text);   // level text in the shared scenario dir (report.mjs / run-ours.mjs write there too)
for (const K of Ks) {
  process.env.BH_ASSET_DIR = path.resolve(scen ? 'out/trace/scenarios' : 'out/trace/s1-scen');
  const g = await launch({ level, seed, sock: `out/ctl/aimtune-${process.pid}.sock`, logFile: `out/trace/aimtune-${process.pid}.log` });
  const table = [], crates = [], liveCrates = new Map(); let kill = -1, aim = [0, 0], crateSeen = false, prevCrates = 0, prevEnemy = null;
  try {
    await g.call('hello'); await g.call('pause', { on: true }); await g.call('seed', { seed }); await g.call('level', { n: level });
    for (let t = 0; t < ticks; t++) {
      if (t === 0) continue;
      let st;
      if (t % 6 === 1) {
        st = await g.call('state');
        const e = st.entities.find((x) => x.kind === TRACK && (kind === 'crate' ? x.active : kind === 'soldier' ? isLandedSoldier(x) : x.active && x.state !== 99));
        const [x, y, z] = e?.pos ?? [0, 0, -9000];
        let err = (360 - Math.atan2(x, -z) * 180 / Math.PI - st.player.yaw) % 360; if (err > 180) err -= 360; if (err < -180) err += 360;
        const rate = err / 6, dx = Math.max(-319, Math.min(319, -Math.sign(rate) * Math.round(Math.sqrt(Math.abs(rate) * 10000))));
        const dy = process.env.DY ? +process.env.DY : kind === 'tank' ? Math.min(80, Math.round(K / Math.hypot(x, z))) : aimDy(x, y, z);   // DY=n: constant pitch offset (scan when K/dist misses)
        table.push([t, t === 1 ? -320 : dx, dy]);
        aim = [table.at(-1)[1], dy];
        await g.call('input', { 'game.aim_x': aim[0], 'game.aim_y': aim[1] });
      }
      for (const e of ev) {
        if (e.lbutton && t === e.tick) await g.call('input', { 'game.fire': true, ticks: e.duration });
        if (e.key !== undefined && t === e.tick) await g.call('input', { [`game.${KEY_TO_CTL[e.key]}`]: true });
      }
      await g.call('step', { n: 1 });
      if (kill < 0 && t > (kind === 'tank' ? 250 : 1) && kind !== 'crate') {
        const s2 = await g.call('state');
        const hit = JET ? !s2.entities.some((x) => x.kind === 'jet' && x.active)
          : kind === 'soldier' ? (prevEnemy !== null && s2.enemy < prevEnemy && (!fire || t >= fire))
          : (kind === 'cobra' || kind === 'ch53') ? (s2.enemy === 0 || s2.entities.some((x) => x.kind === TRACK && x.state === 99))
          : s2.enemy === 0;
        if (hit) kill = t;
        prevEnemy = s2.enemy;
      }
      if (kind === 'crate') {   // track all crate trajectories and detect shot/despawn
        const s2 = await g.call('state'), now = new Map();
        for (const e of s2.entities.filter((x) => x.kind === 'crate' && x.active)) {
          now.set(e.slot, e);
          let c = liveCrates.get(e.slot);
          if (c && Math.hypot(c.pos1[0] - e.pos[0], c.pos1[2] - e.pos[2]) > 600) { crates.push(c); c = null; }
          if (!c) c = { slot: e.slot, sub: e.sub, birth: t, pos0: e.pos };
          c.end = t; c.pos1 = e.pos;
          liveCrates.set(e.slot, c);
        }
        for (const [slot, c] of liveCrates) if (!now.has(slot)) { crates.push(c); liveCrates.delete(slot); }
        if (now.size > 0) crateSeen = true;
        if (kill < 0 && (fire ? t >= fire && now.size < prevCrates : crateSeen && now.size === 0)) kill = t;
        prevCrates = now.size;
      }
    }
    await g.call('quit').catch(() => {});
  } finally { g.close(); g.kill(); }
    for (const c of [...crates, ...liveCrates.values()].sort((a, b) => a.birth - b.birth || a.slot - b.slot)) {
      console.log(`crate slot=${c.slot} sub=${c.sub} t${c.birth}..t${c.end} pos0=[${c.pos0.map((v) => v.toFixed(1)).join(',')}] pos1=[${c.pos1.map((v) => v.toFixed(1)).join(',')}]`);
    }
    console.log(`seed ${seed} K ${K} kill@${kill} ${JSON.stringify(table)}`);
  }
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  await main();
}
