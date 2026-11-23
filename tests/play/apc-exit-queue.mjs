// SPEC-GAME-080: the six soldiers leave the exit state (state 9) one at a time, 10 ticks apart, behind the hull.
import { exitQueue } from './lib/queue.mjs';
export default {
  name: 'apc-exit-queue', level: 1, seed: 42, timeout: 240,
  steps: [
    { cheat: 'invulnerable', on: true },
    { spawn: 'apc1', x: 0, z: 6000 },
    // state 7 = ramp raising, 8 = wait (set on the deploy tick)
    { wait_until: { count: { slot: '$slot', state: 8 }, ge: 1 }, timeout: 900, every: 1 },
    async (t) => exitQueue(t, { slot: t.vars.slot, gap: 10, tol: 1, ticks: 90, shot: 'exit', shotAt: 40 }),
  ],
};
