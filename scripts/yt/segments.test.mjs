// Run: node --test scripts/yt/
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { parseTsv } from './scan.mjs';
import { isLevelBanner, segment } from './segments.mjs';

// 30 fps, 24 s, synthetic. HUD absent 0-2 s and 22-24 s; a 0.4 s HUD blip at 20 s (must merge);
// NEXT LEVEL banner 10.0-14.7 s; one hard cut at 16.667 s (frame_diff 120) inside play.
function synth(bannerFrames = 141, boxAfterCut = 200) {
  const lines = ['frame\tt_ms\tbanner_luma\tbanner_ymin\tbanner_ymax\thud_present\tlevel_box_luma\tframe_diff'];
  for (let i = 0; i < 720; i++) {
    const banner = i >= 300 && i < 300 + bannerFrames;
    const hud = i < 60 || i >= 660 || (i >= 600 && i < 612) ? 0 : 1;
    const diff = i === 500 ? 120 : 2;
    const box = i >= 500 ? boxAfterCut : 200;
    lines.push([i, Math.round((i * 1000) / 30), banner ? 110 : 5, banner ? 20 : 100, banner ? 240 : 120, hud, box, i ? diff : ''].join('\t'));
  }
  return parseTsv(lines.join('\n') + '\n');
}

test('isLevelBanner accepts runs of 4.4 s or more, one frame of slack below 30 fps', () => {
  assert.equal(isLevelBanner({ length_ms: 4700 }, 30), true);
  assert.equal(isLevelBanner({ length_ms: 5000 }, 30), true);
  assert.equal(isLevelBanner({ length_ms: 4900 }, 30), true);
  assert.equal(isLevelBanner({ length_ms: 6500 }, 30), true);
  assert.equal(isLevelBanner({ length_ms: 4360 }, 25), true);
  assert.equal(isLevelBanner({ length_ms: 4300 }, 30), false);
  assert.equal(isLevelBanner({ length_ms: 3000 }, 24), false);
});

test('segment accepts 5.0 s and 4.9 s banners as level ends, noting the length', () => {
  for (const [frames, secs] of [[150, '5.00'], [147, '4.90']]) {
    const b = segment(synth(frames), { fps: 30, first: 1, last: 2 }).find((s) => s.type === 'banner');
    assert.equal(b.level_guess, 1, secs);
    assert.match(b.notes, new RegExp(`run ${secs} s`));
  }
});

test('segment yields intro, play split by banner and hard cut, outro, with level guesses', () => {
  const segs = segment(synth(), { fps: 30, first: 1, last: 2 });
  const got = segs.map((s) => [s.type, s.t_start_ms, s.t_end_ms, s.level_guess, s.notes.split(' (')[0]]);
  assert.deepEqual(got, [
    ['intro', 0, 2000, '', ''],
    ['play', 2000, 10000, 1, ''],
    ['banner', 10000, 14700, 1, 'NEXT LEVEL banner'],
    ['play', 14700, 16667, 2, 'edited?'],
    ['play', 16667, 22000, 2, 'edited?'],
    ['outro', 22000, 24000, '', ''],
  ]);
});

test('a hard cut that changes the level box, with no banner, starts a new level', () => {
  const play = segment(synth(141, 60), { fps: 30, first: 1, last: 3 }).filter((s) => s.type === 'play');
  assert.deepEqual(play.map((s) => [s.level_guess, s.notes]), [[1, ''], [2, 'edited?'], [3, 'level start: hard cut, no banner']]);
  assert.equal(play.length, 3);
});

test('segment flags a file whose banners do not reach the claimed last level', () => {
  const segs = segment(synth(), { fps: 30, first: 1, last: 3 });
  const lastPlay = segs.filter((s) => s.type === 'play').at(-1);
  assert.match(lastPlay.notes, /file claims 1-3, banners give up to 2/);
});
