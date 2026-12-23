import { test } from 'node:test';
import assert from 'node:assert/strict';
import { bursts, env, fadeStart, findSample, gainCurve, levelDiff } from './audiocmp.mjs';

const rate = 8000;
let s = 1; const noise = () => ((s = (s * 1103515245 + 12345) % 2147483648) / 1073741824 - 1);
const music = Float32Array.from({ length: rate * 12 }, (_, i) => noise() * (0.2 + 0.15 * Math.sin(i / 900) + 0.1 * Math.sin(i / 2300)));

test('gain curve recovers a play fade and tells it from silence or a cut', () => {
  const from = rate, click = 3, n = rate * 5;
  const run = (gain) => { const x = Float32Array.from({ length: n }, (_, i) => music[from + i] * gain(i / rate - click)); return fadeStart(gainCurve(env({ x, rate }), env({ x: music, rate }), 280).curve, 'play'); };
  const good = run((t) => (t <= 0 ? 1 : Math.max(0, 64 - Math.trunc(t * 100)) / 64));
  assert.ok(good.err < 0.7, `error ${good.err}`); assert.ok(Math.abs(good.s - 20) <= 3, `start ${good.s}`);
  assert.ok(run((t) => (t <= 0 ? 1 : 0)).err > 1.5, 'a cut is not the fade');
});

test('sample gain is found inside a louder mix', () => {
  let v = 0; const t = Float32Array.from({ length: 4000 }, () => (v = 0.85 * v + 0.3 * noise())), x = Float32Array.from(music.subarray(0, 40000));
  for (let i = 0; i < t.length; i++) x[12345 + i] += 0.5 * t[i];
  const r = findSample(x, t); assert.equal(r.at, 12345); assert.ok(Math.abs(r.gain - 0.5) < 0.03, `gain ${r.gain}`);
});

test('bursts splits sounds on silence', () => {
  const x = new Float32Array(rate * 3); for (const at of [0.5, 1.5]) for (let i = 0; i < rate * 0.2; i++) x[at * rate + i] = 0.3 * noise();
  assert.deepEqual(bursts({ x, rate }).map((b) => Math.round(b.start * 10) / 10), [0.5, 1.5]);
});
test('levelDiff: finds the shift and the level of the same tune', () => {
  const tune = Array.from({ length: 300 }, (_, i) => 0.1 + 0.08 * Math.sin(i * i / 700)), b = tune.slice(40, 240).map((v) => v * 0.5);
  const r = levelDiff(tune, b, 200); assert.ok(Math.abs(r.diff + 6.02) < 0.05 && r.r > 0.999, JSON.stringify(r));
});
