import { sideCam } from './camera.mjs';
// Shared check for the APC / CH53 exit queue: step one tick at a time, note the tick each new soldier leaves state 9 (SO_EXIT).
export async function exitQueue(t, { slot, gap, tol, ticks, shot, shotAt, behind }) {
  const get = async () => (await t.call('state', { all: true, kinds: ['soldier', 'apc1', 'ch53'] })).entities;
  let es = await get();
  const hull = es.find((e) => e.slot === slot);
  const ids = es.filter((e) => e.kind === 'soldier').map((e) => e.slot);
  t.assert(ids.length === 6, `expected 6 soldiers at the release, got ${ids.length}`);
  t.assert(ids.every((i) => es.find((e) => e.slot === i).state === 9), 'soldiers must start in the exit state (9)');
  const left = {}, land = {};
  for (let k = 1; k <= ticks; k++) {
    await t.call('step', { n: 1 });
    if (k === shotAt && shot) {                                    // review shot from the side (free-fly), then back to the gun view
      await sideCam(t, hull);
      await t.call('screenshot', { path: `out/play/${t.run}/${t.name}/${shot}.png` }); t.artifacts.push(`out/play/${t.run}/${t.name}/${shot}.png`);
      await t.call('cheat', { action: 'free_fly', on: false });
    }
    es = await get();
    for (const i of ids) { const e = es.find((x) => x.slot === i); if (e && e.state !== 9 && left[i] === undefined) { left[i] = k; land[i] = e.pos; } }
  }
  const ticksOf = ids.map((i) => left[i]).sort((a, b) => a - b);
  t.notes.push(`left at ${ticksOf.join(',')}`);
  t.assert(ticksOf.length === 6 && ticksOf.every((v) => v !== undefined), `not all soldiers left the exit state: ${ticksOf}`);
  const gaps = ticksOf.slice(1).map((v, i) => v - ticksOf[i]);
  const bad = gaps.filter((g) => Math.abs(g - gap) > tol);
  t.assert(bad.length <= (gap === 13 ? 1 : 0) && bad.every((g) => Math.abs(g - gap) <= 1 + tol), `gaps ${gaps} not ${gap} +-${tol}`);
  const rad = (p) => Math.hypot(p[0], p[2]);
  if (behind) t.assert(ids.every((i) => Math.abs(Math.hypot(land[i][0] - hull.pos[0], land[i][2] - hull.pos[2]) - behind) < 14), `landing not ${behind} behind the hull`);
  else t.assert(ids.every((i) => rad(land[i]) > rad(hull.pos)), 'a soldier landed nearer the gun than the hull centre');
}
