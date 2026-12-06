#!/usr/bin/env node
// Tune a SHOT_AIM table (scripts/trace/scenarios.mjs, scenario tank-shot) for one seed on OUR port, closed loop.
//   SEED=3 KS=150000,170000 node tools/trace/p9/aimtune.mjs   -> one line per K: kill tick (enemy 0) and the table as JSON
// Facts measured on the port: yaw step per tick = -sign(dx)*dx^2/10000 (dx 320 acts as -320), pitch = -0.2*dy (a position, not a rate),
// yaw = 360 - atan2(x, -z) deg at the tank, pitch needed ~ K/horizontal distance (shell drop; K ~ 1.7e5..1.9e5 on seeds 1, 2).
// Block of 6 ticks like the shipped tables. The level file must already be out/trace/s1-scen/Level_81 (compare.mjs writes it).
import path from 'node:path';
import { launch } from '../../../scripts/ctl-client.mjs';
import { shotInput } from '../../../scripts/trace/scenarios.mjs';
const seed = +process.env.SEED, Ks = (process.env.KS ?? '180000').split(',').map(Number);
const ev = shotInput(seed, []).events.filter((e) => e.dx === undefined);
for (const K of Ks) {
  process.env.BH_ASSET_DIR = path.resolve('out/trace/s1-scen');
  const g = await launch({ level: 81, seed, sock: `out/ctl/aimtune-${process.pid}.sock`, logFile: `out/trace/aimtune-${process.pid}.log` });
  const table = []; let kill = -1, aim = [0, 0];
  try {
    await g.call('hello'); await g.call('pause', { on: true }); await g.call('seed', { seed }); await g.call('level', { n: 81 });
    for (let t = 0; t < 450; t++) {
      if (t === 0) continue;
      let st;
      if (t % 6 === 1) {
        st = await g.call('state');
        const e = st.entities.find((x) => x.kind === 'tank');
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
        if (e.key !== undefined && t === e.tick) await g.call('input', { 'game.next_weapon': true });
      }
      await g.call('step', { n: 1 });
      if (kill < 0 && t > 250 && (await g.call('state')).enemy === 0) kill = t;
    }
    await g.call('quit').catch(() => {});
  } finally { g.close(); g.kill(); }
  console.log(`seed ${seed} K ${K} kill@${kill} ${JSON.stringify(table)}`);
}
