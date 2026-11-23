// A jet and a cobra must stay in `state` (active) for their whole pass while within 20000 of the gun; neither has a leave rule inside that box.
const near = (e) => Math.max(Math.abs(e.pos[0]), Math.abs(e.pos[2])) < 20000;
export default {
  name: 'aircraft-pass', level: 1, seed: 42, timeout: 180,
  steps: [
    { cheat: 'invulnerable', on: true },
    { spawn: 'jet' }, async (t) => { t.vars.jet = t.vars.slot; },
    { spawn: 'cobra' }, async (t) => { t.vars.cobra = t.vars.slot; },
    async (t) => {
      const seen = { jet: 0, cobra: 0 };
      for (let i = 0; i < 80; i++) {                                  // 800 ticks, checked every 10
        await t.call('step', { n: 10 });
        const es = (await t.call('state', { all: true })).entities;
        for (const k of ['jet', 'cobra']) {
          const e = es.find((x) => x.slot === t.vars[k]);
          t.assert(e, `${k} slot freed at tick ${i * 10 + 10}`);
          if (e.active) seen[k]++;
          t.assert(e.active || !near(e), `${k} vanished at tick ${i * 10 + 10} while near the gun (pos ${e.pos.map(Math.round)}, kind ${e.kind})`);
        }
      }
      t.assert(seen.jet > 0 && seen.cobra > 0, 'neither aircraft was ever active');
    },
  ],
};
