// Run: node --test scripts/yt/
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { bannerOn, parseMetadata, parseTsv, runs } from './scan.mjs';

// 30 fps synthetic tsv: banner dark box on for frames 30..170 (141 frames = 4.70 s).
test('runs turns a synthetic 30 fps banner tsv into one 4.70 s run', () => {
  const lines = ['frame\tt_ms\tbanner_luma\tbanner_ymin\tbanner_ymax'];
  for (let i = 0; i < 300; i++) {
    const on = i >= 30 && i <= 170;
    lines.push([i, Math.round((i * 1000) / 30), on ? 110 : 5, on ? 20 : 2, on ? 240 : 30].join('\t'));
  }
  const rows = parseTsv(lines.join('\n') + '\n');
  assert.equal(rows[0].t_ms, 0);
  assert.equal(rows[30].banner_ymax, 240);
  const r = runs(rows, bannerOn);
  assert.deepEqual(r, [{ start_ms: 1000, end_ms: 5700, length_ms: 4700, frames: 141 }]);
});

test('runs ends a run at the last row and handles runs at both edges', () => {
  const rows = [0, 1, 2, 3].map((i) => ({ t_ms: i * 100, on: i !== 1 }));
  assert.deepEqual(
    runs(rows, (r) => r.on),
    [
      { start_ms: 0, end_ms: 100, length_ms: 100, frames: 1 },
      { start_ms: 200, end_ms: 400, length_ms: 200, frames: 2 },
    ],
  );
});

test('parseMetadata reads pts_time and signalstats keys per frame', () => {
  const text = [
    'frame:0    pts:0       pts_time:0',
    'lavfi.signalstats.YAVG=215.995',
    'lavfi.signalstats.UAVG=128',
    'frame:1    pts:512     pts_time:0.0333333',
    'lavfi.signalstats.YAVG=0',
  ].join('\n');
  assert.deepEqual(parseMetadata(text), [
    { t_ms: 0, s: { YAVG: 215.995, UAVG: 128 } },
    { t_ms: 33, s: { YAVG: 0 } },
  ]);
});
