import assert from 'node:assert/strict';
import { sideCam } from './camera.mjs';
// Shared check for the APC / CH53 exit queue: step one tick at a time, note the tick each new soldier leaves state 9 (SO_EXIT).
export async function exitQueue(g, { slot, gap, tol, ticks, shot, shotAt, behind, offsets }) {
  const get = async () => (await g.state({ all: true, kinds: ['soldier', 'apc1', 'ch53'] })).entities;
  let es = await get();
  const hull = es.find((e) => e.slot === slot);
  const ids = es.filter((e) => e.kind === 'soldier').map((e) => e.slot);
  assert(ids.length === 6, `expected 6 soldiers at the release, got ${ids.length}`);
  assert(ids.every((i) => es.find((e) => e.slot === i).state === 9), 'soldiers must start in the exit state (9)');
  const left = {}, land = {};
  for (let k = 1; k <= ticks; k++) {
    await g.step(1);
    if (k === shotAt && shot) {                                    // review shot from the side (free-fly), then back to the gun view
      await sideCam(g, hull);
      await g.shot(shot);
      await g.cheat('free_fly', { on: false });
    }
    es = await get();
    for (const i of ids) { const e = es.find((x) => x.slot === i); if (e && e.state !== 9 && left[i] === undefined) { left[i] = k; land[i] = e.pos; } }
  }
  const ticksOf = ids.map((i) => left[i]).sort((a, b) => a - b);
  console.log(`left at ${ticksOf.join(',')}`);
  assert(ticksOf.length === 6 && ticksOf.every((v) => v !== undefined), `not all soldiers left the exit state: ${ticksOf}`);
  const gaps = ticksOf.slice(1).map((v, i) => v - ticksOf[i]);
  const bad = gaps.filter((g) => Math.abs(g - gap) > tol);
  assert(bad.length <= (gap === 13 ? 1 : 0) && bad.every((g) => Math.abs(g - gap) <= 1 + tol), `gaps ${gaps} not ${gap} +-${tol}`);
  const rad = (p) => Math.hypot(p[0], p[2]);
  if (offsets) {   // a soldier starts `offsets[k]` behind the hull and slides 6 per tick for left + 1 ticks (the hull is level with the terrain it landed on, so the landing distance depends on the slope under it, the walk does not)
    const ds = ids.map((i) => Math.hypot(land[i][0] - hull.pos[0], land[i][2] - hull.pos[2]));
    assert(ds.every((d, k) => Math.abs(d - (offsets[k] + 6 * (left[ids[k]] + 1))) < 14), `landing not offset + 6 * (ticks + 1) behind the hull: ${ds.map((d) => d.toFixed(1))}`);
  }
  else if (behind) { const ds = ids.map((i) => Math.hypot(land[i][0] - hull.pos[0], land[i][2] - hull.pos[2])); assert(ds.every((d) => Math.abs(d - behind) < 14), `landing not ${behind} behind the hull: ${ds.map((d) => d.toFixed(1))}`); }
  else assert(ids.every((i) => rad(land[i]) > rad(hull.pos)), 'a soldier landed nearer the gun than the hull centre');
}
