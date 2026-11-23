// SPEC-GAME-082: a paratrooper hangs (state 1) and falls 10 per tick: 370..580 ticks from the C130 altitudes 4000..6047, then lands (state 10) and chooses.
const FALL = 1, LAND = 10;
export default {
  name: 'paratroop-drop', level: 2, seed: 42, timeout: 400,
  steps: [
    { cheat: 'invulnerable', on: true },
    // level 2's own C130 carries troops (level 1's is commented out, and a spawned extra one has no cargo)
    async (t) => {
      const soldiers = async () => (await t.call('state', { kinds: ['soldier'] })).entities;
      let s, waited = 0;
      while (!(s = (await soldiers()).find((e) => e.state === FALL))) { t.assert(++waited < 700, 'no paratrooper within 3500 ticks'); await t.call('step', { n: 5 }); }
      const id = s.slot, y0 = s.pos[1];
      let ticks = 0, e = s;
      while (e && e.state === FALL) {
        if (ticks === Math.floor((y0 - 400) / 10) - 15) await t.call('record_start', { dir: `out/rec/${t.run}/${t.name}/1`, every: 1 });
        await t.call('step', { n: 1 }); ticks++; e = (await soldiers()).find((x) => x.slot === id);
      }
      try { await t.call('record_stop', {}); } catch {}
      t.notes.push(`hung at y ${y0.toFixed(0)}, fell ${ticks} ticks`);
      t.assert(e && e.state === LAND, `expected the land state, got ${e && e.state}`);
      t.assert(ticks >= 370 - 40 && ticks <= 580, `fall of ${ticks} ticks is outside 330..580`);
      await t.call('step', { n: 10 });
      e = (await soldiers()).find((x) => x.slot === id);
      t.assert(e && e.state !== LAND && e.state !== FALL, 'soldier did not leave the land state after 10 ticks');
    },
  ],
};
