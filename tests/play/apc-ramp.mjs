// SPEC-ENGINE-075: the APC and CH53 ramps hinge about X; review shots from the side at ramp 0 / 60 / 120 and CH53 35 (no baseline until FX-25).
import { sideCam } from './lib/camera.mjs';
const shot = async (t, name) => { const p = `out/play/${t.run}/${t.name}/${name}.png`; await t.call('screenshot', { path: p }); t.artifacts.push(p); };
const get = async (t, kind, slot) => (await t.call('state', { kinds: [kind] })).entities.find((e) => e.slot === slot);
export default {
  name: 'apc-ramp', level: 1, seed: 42, timeout: 300,
  steps: [
    { cheat: 'invulnerable', on: true },
    { spawn: 'apc1', x: 3000, z: 3000 },
    async (t) => {
      const slot = t.vars.slot; let e;
      for (let i = 0; i < 900 && (e = await get(t, 'apc1', slot)).state < 7; i++) await t.call('step', { n: 1 });   // 7 = ramp raising
      t.assert(e.state === 7, 'APC never started its ramp');
      await t.call('record_start', { dir: `out/rec/${t.run}/${t.name}/1`, every: 2 });
      await sideCam(t, e, { back: 150 });
      const seen = [];
      for (const want of [0, 60, 120]) {
        while ((e = await get(t, 'apc1', slot)).ramp < want - 1e-3 && e.state === 7) await t.call('step', { n: 1 });
        seen.push(e.ramp); await shot(t, `ramp-${want}`);
      }
      for (let i = 0; i < 20; i++) await t.call('step', { n: 1 });
      await t.call('record_stop', {}); t.artifacts.push(`out/rec/${t.run}/${t.name}/1`);
      t.notes.push(`ramp angles at the shots: ${seen.join(',')}`);
      t.assert(seen[1] >= 60 && seen[2] >= 120 - 1e-3, 'ramp did not reach 60 / 120');
    },
    { cmd: 'level', n: 1, seed: 42 },
    { cheat: 'invulnerable', on: true },
    { spawn: 'ch53' },
    async (t) => {
      const slot = t.vars.slot; let e, n = 0;
      while ((e = await get(t, 'ch53', slot)).ramp < 35 - 1e-3) { await t.call('step', { n: 1 }); t.assert(++n < 3000, 'CH53 never opened its ramp'); }
      await sideCam(t, e, { back: 150, dist: 1800 });
      await shot(t, 'ch53-ramp-35');
    },
  ],
};
