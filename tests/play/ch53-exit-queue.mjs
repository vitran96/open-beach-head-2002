// SPEC-GAME-081: CH53 offload: leavings 13 +-1 ticks apart (one gap of 14 allowed).
import { exitQueue } from './lib/queue.mjs';
export default {
  name: 'ch53-exit-queue', level: 1, seed: 42, timeout: 300,
  steps: [
    { cheat: 'invulnerable', on: true },
    { spawn: 'ch53' },
    { wait_until: { count: { slot: '$slot', state: 4 }, ge: 1 }, timeout: 3000, every: 1 },   // 4 = offload wait (ramp open, soldiers released)
    async (t) => exitQueue(t, { slot: t.vars.slot, gap: 13, tol: 1, ticks: 110, shot: 'exit', shotAt: 50, behind: 480 }),
  ],
};
