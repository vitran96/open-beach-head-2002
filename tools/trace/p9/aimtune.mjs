#!/usr/bin/env node
// Tune a SHOT_AIM table (scripts/trace/scenarios.mjs, scenario tank-shot) for one seed on OUR port, closed loop.
//   SEED=3 KS=150000,170000 node tools/trace/p9/aimtune.mjs   -> one line per K: kill tick (enemy 0) and the table as JSON
//   --kind jet: tunes a missile on the jet-long level (89) instead: tracks the jet, presses 'm' at FIRE (env, default 0 = none), TICKS (default 1500).
//     Choose FIRE from an ours run of jet-long (the jet altitude below 300); pitch uses DY (constant) or K as for the tank.
//   --kind cobra | ch53: tunes a heli aim table for scenarios cobra-down (91) / ch53-down (90) (1500 ticks); FIRE = lbutton tick after the gate (cobra 590, ch53 900).
//     Paste the printed table into COBRA_AIM / CH53_AIM in scripts/trace/scenarios.mjs. Same closed loop as the tank; K is not used with DY set.
// Facts measured on the port: yaw step per tick = -sign(dx)*dx^2/10000 (dx 320 acts as -320), pitch = -0.2*dy (a position, not a rate),
// yaw = 360 - atan2(x, -z) deg at the tank, pitch needed ~ K/horizontal distance (shell drop; K ~ 1.7e5..1.9e5 on seeds 1, 2).
// Block of 6 ticks like the shipped tables. The level file must already be out/trace/s1-scen/Level_81 (compare.mjs writes it).
import path from 'node:path';
import { launch } from '../../../scripts/ctl-client.mjs';
import fs from 'node:fs';
import { shotInput, SCENARIOS } from '../../../scripts/trace/scenarios.mjs';
import { KEY_TO_CTL } from '../input.mjs';
const seed = +process.env.SEED, Ks = (process.env.KS ?? '180000').split(',').map(Number);
const kind = process.argv.includes('--kind') ? process.argv[process.argv.indexOf('--kind') + 1] : 'tank';
const JET = kind === 'jet';
const scen = SCENARIOS[{ jet: 'jet-long', cobra: 'cobra-down', ch53: 'ch53-down' }[kind]] ?? null;   // jet / cobra / ch53: own level text, 'cobra' / 'ch53' heli kinds
const fire = process.env.FIRE ? +process.env.FIRE : null;   // jet: 'm' tick; cobra / ch53: lbutton tick (after the WPN-07 gate)
const level = scen ? scen.levelNo : 81, ticks = +(process.env.TICKS ?? (scen ? 1500 : 450));
const ev = JET ? (fire ? [{ tick: fire, key: 'm' }] : []) : scen ? (fire ? [{ tick: fire, lbutton: 1, duration: 10 }] : []) : shotInput(seed, []).events.filter((e) => e.dx === undefined);
if (scen) {   // level text in the shared scenario dir (report.mjs / run-ours.mjs write there too)
  fs.mkdirSync(path.resolve('out/trace/scenarios'), { recursive: true });
  fs.writeFileSync(path.resolve(`out/trace/scenarios/Level_${level}`), scen.text);
}
for (const K of Ks) {
  process.env.BH_ASSET_DIR = path.resolve(scen ? 'out/trace/scenarios' : 'out/trace/s1-scen');
  const g = await launch({ level, seed, sock: `out/ctl/aimtune-${process.pid}.sock`, logFile: `out/trace/aimtune-${process.pid}.log` });
  const table = []; let kill = -1, aim = [0, 0];
  try {
    await g.call('hello'); await g.call('pause', { on: true }); await g.call('seed', { seed }); await g.call('level', { n: level });
    for (let t = 0; t < ticks; t++) {
      if (t === 0) continue;
      let st;
      if (t % 6 === 1) {
        st = await g.call('state');
        const e = st.entities.find((x) => x.kind === kind);
        const [x, , z] = e?.pos ?? [0, 0, -9000];
        let err = (360 - Math.atan2(x, -z) * 180 / Math.PI - st.player.yaw) % 360; if (err > 180) err -= 360; if (err < -180) err += 360;
        const rate = err / 6, dx = Math.max(-319, Math.min(319, -Math.sign(rate) * Math.round(Math.sqrt(Math.abs(rate) * 10000))));
        const dy = process.env.DY ? +process.env.DY : Math.min(80, Math.round(K / Math.hypot(x, z)));   // DY=n: constant pitch offset (scan when K/dist misses)
        table.push([t, t === 1 ? -320 : dx, dy]);
        aim = [table.at(-1)[1], dy];
        await g.call('input', { 'game.aim_x': aim[0], 'game.aim_y': aim[1] });
      }
      for (const e of ev) {
        if (e.lbutton && t === e.tick) await g.call('input', { 'game.fire': true, ticks: e.duration });
        if (e.key !== undefined && t === e.tick) await g.call('input', { [`game.${KEY_TO_CTL[e.key]}`]: true });
      }
      await g.call('step', { n: 1 });
      if (kill < 0 && t > 250) { const s2 = await g.call('state'); if (JET ? !s2.entities.some((x) => x.kind === 'jet' && x.active) : s2.enemy === 0) kill = t; }
    }
    await g.call('quit').catch(() => {});
  } finally { g.close(); g.kill(); }
  console.log(`seed ${seed} K ${K} kill@${kill} ${JSON.stringify(table)}`);
}
