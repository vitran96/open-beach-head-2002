// SPEC-GAME-086 smoke: one burst tick at three soldiers 100 apart never kills more than one (the box is 60 wide).
export default {
  name: 'soldier-hit-line', level: 1, seed: 42,
  steps: [
    { cheat: 'invulnerable', on: true },
    { cheat: 'infinite_ammo', on: true },
    { spawn: 'soldier', x: -100, z: 3000 }, { spawn: 'soldier', x: 0, z: 3000 }, { spawn: 'soldier', x: 100, z: 3000 },
    { input: { fire: true }, ticks: 1 }, { step: 1 },
    { step: 14 },
    async (t) => {
      const es = (await t.call('state', { kinds: ['soldier'], all: true })).entities;
      const dead = es.filter((e) => e.state === 7).length;               // SO_DYING
      t.notes.push(`${es.length} soldiers, ${dead} dying`);
      t.assert(es.length === 3 && dead <= 1, `expected at most 1 of 3 dead, got ${dead}`);
    },
  ],
};
