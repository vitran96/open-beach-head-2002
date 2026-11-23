// SPEC-GAME-083/087: a squad from one APC spreads out sideways: mean lateral SD over seeds 1..10 > 150 (a column gives < 30).
const sd = (v) => { const m = v.reduce((a, b) => a + b, 0) / v.length; return Math.sqrt(v.reduce((a, b) => a + (b - m) ** 2, 0) / v.length); };
export default {
  name: 'soldier-spread', level: 1, seed: 1, timeout: 900,
  steps: [
    async (t) => {
      const sds = [];
      for (let seed = 1; seed <= 10; seed++) {
        await t.call('level', { n: 1, seed });
        await t.call('pause', { on: true });
        await t.call('cheat', { action: 'invulnerable', on: true });
        await t.call('cheat', { action: 'spawn', kind: 'apc1', x: 0, z: 5000 });
        const slot = t.vars.slot;
        let apc, waited = 0;
        for (;;) {                                                       // APC state 8 = unloaded, waiting
          await t.call('step', { n: 4 });
          apc = (await t.call('state', { kinds: ['apc1'] })).entities.find((e) => e.slot === slot);
          if (apc.state >= 8 || ++waited > 400) break;
        }
        t.assert(apc.state >= 8, `seed ${seed}: APC never unloaded`);
        const rec = seed === 1;                                          // seed 1 is recorded for review (frames in out/rec)
        if (rec) await t.call('record_start', { dir: `out/rec/${t.run}/${t.name}/1`, every: 1 });
        if (rec) for (let i = 0; i < 68; i++) await t.call('step', { n: 4 }); else await t.call('step', { n: 72 + 200 });   // a recording grabs one frame per step call                           // last landing + 200
        if (rec) { await t.call('record_stop', {}); t.artifacts.push(`out/rec/${t.run}/${t.name}/1`); }
        const ss = (await t.call('state', { kinds: ['soldier'] })).entities.filter((e) => e.parent === slot);
        t.assert(ss.length >= 3, `seed ${seed}: only ${ss.length} soldiers of the squad survive`);
        const l = Math.hypot(apc.pos[0], apc.pos[2]), ux = apc.pos[0] / l, uz = apc.pos[2] / l;
        const lat = ss.map((e) => e.pos[0] * uz - e.pos[2] * ux);       // offset perpendicular to the gun-APC line
        sds.push(sd(lat));
      }
      const mean = sds.reduce((a, b) => a + b, 0) / sds.length;
      t.notes.push(`lateral SD per seed: ${sds.map((v) => v.toFixed(0)).join(' ')}; mean ${mean.toFixed(0)}`);
      t.assert(mean > 150, `mean lateral SD ${mean.toFixed(0)} <= 150`);
    },
  ],
};
