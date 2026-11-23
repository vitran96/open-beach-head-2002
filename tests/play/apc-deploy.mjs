// A spawned APC1 drives in, halts inside 2800 of the gun and unloads its 6 soldiers (SPEC-GAME-016).
export default {
  name: 'apc-deploy', level: 1, seed: 42,
  steps: [
    { cheat: 'invulnerable', on: true },
    async (t) => { t.vars.before = (await t.call('state', { kinds: ['soldier'] })).entities.length; },
    { spawn: 'apc1', x: 0, z: 6000 },
    // state 6 = stopping, 7 = ramp, 8 = wait: the unit has halted and deploys
    { wait_until: { count: { slot: '$slot', state: 8 }, ge: 1 }, timeout: 600, every: 5 },
    async (t) => {
      const n = (await t.call('state', { kinds: ['soldier'] })).entities.length;
      t.assert(n - t.vars.before === 6, `expected 6 new soldiers, got ${n - t.vars.before}`);
    },
  ],
};
