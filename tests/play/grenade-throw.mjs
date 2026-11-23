// SPEC-ENGINE-076 (FX-26): a grenade is a camera-facing quad, not an edge-on line. FX-20 extends this case with the throw itself.
import { project } from './lib/camera.mjs';
import { decodePng } from '../../scripts/png.mjs';
import fs from 'node:fs';
export default {
  name: 'grenade-throw', level: 1, seed: 42,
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
  ],
};
