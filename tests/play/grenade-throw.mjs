// SPEC-ENGINE-076 (FX-26): a grenade is a camera-facing sprite. SPEC-GAME-085 (FX-20): settled grenadiers throw.
import { project } from './lib/camera.mjs';
import { decodePng } from '../../scripts/png.mjs';
import fs from 'node:fs';
export default {
  name: 'grenade-throw', level: 1, seed: 42, timeout: 300,
  steps: [
    { cheat: 'invulnerable', on: true },
    { input: { aim_x: 319 }, ticks: 6 }, { step: 6 },                       // turn the view ~38 degrees so a fixed-yaw quad would be oblique
    { spawn: "grenade", dist: 900 },
    { screenshot_raw: 'flight' },
    async (t) => {
      const s = await t.call('state', { kinds: ['grenade'] });
      const e = s.entities[0];
      const pt = project(s.player, e.pos);
      const im = decodePng(fs.readFileSync(`out/play/${t.run}/${t.name}/flight.png`));
      t.notes.push(`grenade at ${pt.x.toFixed(0)},${pt.y.toFixed(0)} depth ${pt.z.toFixed(0)}, expect ${(16 * 800 / pt.z).toFixed(1)} x ${(30 * 800 / pt.z).toFixed(1)} px`);
      t.assert(pt.x > 0 && pt.x < im.w && pt.y > 0 && pt.y < im.h, 'grenade off screen');
    },
    // 12 soldiers on a ring of radial 650 settle at once; about 3 of them are grenadiers and throw within ~110 ticks
    { cmd: 'level', n: 1, seed: 42 },
    { cheat: 'invulnerable', on: true },
    async (t) => {
      for (let i = 0; i < 12; i++) {
        const a = i * Math.PI / 6;
        await t.call('cheat', { action: 'spawn', kind: 'soldier', x: Math.round(650 * Math.sin(a)), z: Math.round(650 * Math.cos(a)) });
      }
      let n = 0, g;
      for (let tick = 0; tick < 1500 && !g; tick++) {
        await t.call('step', { n: 1 });
        g = (await t.call('state', { kinds: ['grenade'] })).entities[0];
      }
      t.assert(g, 'no grenade was thrown in 1500 ticks');
      await t.call('screenshot', { path: `out/play/${t.run}/${t.name}/throw.png` }); t.artifacts.push(`out/play/${t.run}/${t.name}/throw.png`);
      t.notes.push(`first grenade at ${g.pos.map(Math.round)}`);
    },
  ],
};
