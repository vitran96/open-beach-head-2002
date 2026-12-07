// node --test scripts/trace/label-crop.test.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { stats, bestShift, ratios, parseBox, report } from './label-crop.mjs';

test('stats, shift and ratio on a 1px-shifted 2x gain', () => {
  const w = 8, h = 8;
  const orig = new Array(w * h).fill(0);
  orig[3 * w + 3] = 120; orig[3 * w + 4] = 60;
  const ours = new Array(w * h).fill(0);
  ours[3 * w + 4] = 120; ours[3 * w + 5] = 60; // orig shifted right by 1
  assert.equal(stats(orig).max, 120);
  assert.equal(stats(orig).brightCount, 1);
  assert.deepEqual(bestShift(ours, orig, w, h), { dx: -1, dy: 0, err: 0 });
  assert.deepEqual(ratios([2, 4], [1, 0]), [2]);
});

test('report does not crash on an all-black orig crop', () => {
  const w = 8, h = 8;
  const black = new Array(w * h).fill(0);
  const lines = report(black, black, w, h);
  assert.equal(lines.at(-1), 'ratio ours/orig n=0 (orig is all black in the box)');
});

test('parseBox accepts four integers and rejects anything else', () => {
  assert.deepEqual(parseBox('1,2,30,40'), [1, 2, 30, 40]);
  for (const bad of [undefined, '', '1,2,3', '1,2,3,4,5', '1,2,3,x', '1,2,,4', '1.5,2,3,4', '-1,2,3,4'])
    assert.throws(() => parseBox(bad), /exactly four integers/);
});

test('bestShift rejects boxes smaller than 5x5', () => {
  const px = new Array(4 * 8).fill(0);
  assert.throws(() => bestShift(px, px, 4, 8), /at least 5x5/);
  assert.throws(() => bestShift(px, px, 8, 4), /at least 5x5/);
});
