// SPEC-ENGINE-074: a tank beyond the old 5288 cull (z 5900) is drawn as soon as it exists.
import { project, boxDiff } from './lib/camera.mjs';
export default {
  name: 'far-units-drawn', level: 1, seed: 42,
  steps: [
    { cheat: 'invulnerable', on: true },
    { screenshot_raw: 'before' },
    { spawn: 'tank', x: 700, z: 5900 },
    { step: 1 },
    { screenshot_raw: 'after' },
    async (t) => {
      const s = await t.call('state');
      const e = s.entities.find((x) => x.slot === t.vars.slot);
      const pt = project(s.player, e.pos);
      const d = boxDiff(`out/play/${t.run}/${t.name}/before.png`, `out/play/${t.run}/${t.name}/after.png`, pt.x, pt.y);
      t.notes.push(`tank at ${pt.x.toFixed(0)},${pt.y.toFixed(0)} box diff ${(d * 100).toFixed(1)}%`);
      t.assert(d > 0.01, `tank not drawn: box diff ${(d * 100).toFixed(2)}% at ${pt.x.toFixed(0)},${pt.y.toFixed(0)}`);
    },
  ],
};
