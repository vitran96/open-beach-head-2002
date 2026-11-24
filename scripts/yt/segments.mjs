#!/usr/bin/env node
// Split each scanned playthrough (out/analysis/yt/scan/<id>.tsv, from scan.mjs) into
// intro/outro/gap/play/banner segments, guess the level of each play segment and
// write one label montage per file. Nothing from the video is committed.
// Usage: node scripts/yt/segments.mjs
import { execFile } from 'node:child_process';
import { mkdir, readFile, rm, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { promisify } from 'node:util';
import { ROOT, bannerOn, parseTsv, runs } from './scan.mjs';

const exec = promisify(execFile);
const YT = join(ROOT, 'out', 'analysis', 'yt');
const VIDEO_DIR = join(ROOT, 'out', 'youtube-video-all-level');
const PARALLEL = 2; // files at once, one ffmpeg each
const CUT_DIFF = 60; // frame_diff YAVG of a hard cut (ordinary frames are mostly < 50)
const CUT_QUIET = 15; // a cut is isolated: frames either side differ by less than this
const MERGE_MS = 1000; // HUD-absent or HUD-present blips shorter than this do not split a stretch
const NEAR_BANNER_MS = 1000; // diff spikes this close to a banner belong to the banner
const LABEL_AT_MS = 2000; // label frame: 2 s after the segment start
const LONG_RUN_MS = 5600; // banner runs longer than this are still level ends, flagged in notes
// shortcut: thresholds fitted to ONE case, upgrade when a second level start is confirmed by eye. Level-start cut: strong cut AND "Level N" box jump. Only Y05 65.9 s (diff 112, jump 47) fits;
// Y04 572.7, Y18 159.9, Y22 319.1 (diff 62..87, jump 20..26) are not level starts.
const LEVEL_CUT_DIFF = 100;
const LEVEL_BOX_JUMP = 30;
const LEVELS = 108;
// Night levels with no footage in the inventory (survey section 2).
const NIGHT_MISSING = new Set([36, 51, 52, 53, 54, 66, 67, 68, 69, 81, 82, 83, 84, 95, 96, 97, 98]);

// NEXT LEVEL banner is about 4.67 s (tick-rate analysis). Real ends run 4.63..5.0 s and some runs
// merge with bright neighbours, so any run of 4.4 s or more counts; below 30 fps one frame of slack.
// shortcut: a run merged with a bright neighbour keeps its full length, check long ones by eye, then tighten.
export function isLevelBanner(b, fps) {
  const tol = fps < 30 ? 1000 / fps : 0;
  return b.length_ms >= 4400 - tol;
}

// rows: parsed scan tsv. first/last: the file's claimed level range.
export function segment(rows, { fps, first, last }) {
  const step = rows.length > 1 ? rows[1].t_ms - rows[0].t_ms : 0;
  const fileEnd = rows.at(-1).t_ms + step;
  const banners = runs(rows, bannerOn).filter((b) => isLevelBanner(b, fps));
  const near = (t) => banners.some((b) => t > b.start_ms - NEAR_BANNER_MS && t < b.end_ms + NEAR_BANNER_MS);
  const cutRows = rows
    .filter((r, i) => i > 0 && r.hud_present === 1 && rows[i - 1].hud_present === 1 && r.frame_diff >= CUT_DIFF && !near(r.t_ms)
      && rows[i - 1].frame_diff < CUT_QUIET && (rows[i + 1]?.frame_diff ?? 0) < CUT_QUIET) // explosions are bursts, cuts are single frames
    .map((r) => ({ t: r.t_ms, diff: r.frame_diff, jump: Math.abs(r.level_box_luma - rows[rows.indexOf(r) - 1].level_box_luma) }));
  const cuts = cutRows.map((c) => c.t);
  // A strong hard cut with no banner in front that also changes the "Level N" box starts a level.
  const lvlCuts = new Set(cutRows.filter((c) => c.diff >= LEVEL_CUT_DIFF && c.jump >= LEVEL_BOX_JUMP).map((c) => c.t));
  const levelBefore = (t) => first + banners.filter((b) => b.start_ms < t).length + [...lvlCuts].filter((c) => c <= t).length;
  const splits = [
    ...banners.map((b) => ({ a: b.start_ms, b: b.end_ms, cut: false })),
    ...cuts.map((t) => ({ a: t, b: t, cut: true })),
  ].sort((x, y) => x.a - y.a);

  const out = banners.map((b) => ({
    type: 'banner',
    t_start_ms: b.start_ms,
    t_end_ms: b.end_ms,
    level_guess: levelBefore(b.start_ms),
    notes: `NEXT LEVEL banner (level it ends); run ${(b.length_ms / 1000).toFixed(2)} s`
      + (b.length_ms > LONG_RUN_MS ? '; long run, check by eye' : ''),
  }));
  const piece = (s, e, edited) => ({
    type: 'play',
    t_start_ms: s,
    t_end_ms: e,
    level_guess: levelBefore(s),
    notes: lvlCuts.has(s) ? 'level start: hard cut, no banner' : edited ? 'edited?' : '',
  });

  // HUD-present stretches, with short HUD-absent blips folded in.
  const on = [];
  for (const r of runs(rows, (x) => x.hud_present === 1)) {
    const prev = on.at(-1);
    if (prev && r.start_ms - prev.end_ms < MERGE_MS) prev.end_ms = r.end_ms;
    else on.push({ start_ms: r.start_ms, end_ms: r.end_ms });
  }
  for (const p of on) {
    let cur = p.start_ms;
    let fromCut = false;
    for (const s of splits) {
      if (s.b <= cur || s.a >= p.end_ms) continue;
      if (s.a > cur) out.push(piece(cur, s.a, fromCut || s.cut));
      cur = Math.max(cur, s.b);
      fromCut = s.cut;
    }
    if (p.end_ms > cur) out.push(piece(cur, p.end_ms, fromCut));
  }

  for (const r of runs(rows, (x) => x.hud_present === 0)) {
    const edge = r.start_ms === 0 || r.end_ms >= fileEnd;
    if (r.length_ms < MERGE_MS && !edge) continue;
    const type = r.start_ms === 0 ? 'intro' : r.end_ms >= fileEnd ? 'outro' : 'gap';
    out.push({
      type,
      t_start_ms: r.start_ms,
      t_end_ms: r.end_ms,
      level_guess: '',
      notes: type === 'gap' ? 'HUD absent mid-file (not a level end banner; GAME OVER candidate)' : '',
    });
  }

  const plays = out.filter((s) => s.type === 'play');
  const top = Math.max(0, ...plays.map((s) => s.level_guess));
  if (plays.length && top !== last) {
    const lp = plays.at(-1);
    lp.notes = [lp.notes, `file claims ${first}-${last}, banners give up to ${top}`].filter(Boolean).join('; ');
  }
  return out.sort((a, b) => a.t_start_ms - b.t_start_ms);
}

async function montage(row, plays, tmp, png) {
  await mkdir(tmp, { recursive: true });
  const args = [];
  for (const s of plays) {
    const long = s.t_end_ms - s.t_start_ms > LABEL_AT_MS;
    const t = long ? s.t_start_ms + LABEL_AT_MS : (s.t_start_ms + s.t_end_ms) / 2;
    const f = join(tmp, `${s.seg_no}.png`);
    await exec(
      'ffmpeg',
      ['-hide_banner', '-v', 'error', '-y', '-ss', (t / 1000).toFixed(3), '-i', join(VIDEO_DIR, row.file), '-frames:v', '1',
        '-vf', 'scale=1280:718,crop=200:34:540:0', f],
      { cwd: ROOT },
    );
    args.push('-label', `seg ${s.seg_no} L${s.level_guess} t=${(t / 1000).toFixed(1)}`, f);
  }
  await exec('magick', ['montage', ...args, '-tile', '4x', '-geometry', '+6+6', '-pointsize', '14', '-background', '#222', '-fill', 'white', png], { cwd: ROOT });
  await rm(tmp, { recursive: true, force: true });
}

async function doFile(row) {
  const rows = parseTsv(await readFile(join(YT, 'scan', `${row.id}.tsv`), 'utf8'));
  const [first, last] = row.levels_claimed.split('-').map(Number);
  const segs = segment(rows, { fps: row.fps, first, last });
  segs.forEach((s, i) => {
    s.seg_no = i + 1;
  });
  const plays = segs.filter((s) => s.type === 'play');
  if (plays.length) await montage(row, plays, join(YT, 'labels', `${row.id}.tmp`), join(YT, 'labels', `${row.id}.png`));
  return segs.map((s) => ({ id: row.id, file: row.file, ...s }));
}

async function main() {
  const inventory = parseTsv(await readFile(join(YT, 'inventory.tsv'), 'utf8'));
  const todo = inventory.filter((r) => r.dup_of === '-'); // Y34 is a byte-identical copy of Y33
  await mkdir(join(YT, 'labels'), { recursive: true });
  const perFile = new Map();
  let next = 0;
  const worker = async () => {
    while (next < todo.length) {
      const row = todo[next++];
      perFile.set(row.id, await doFile(row));
      console.log(`${row.id} ok`);
    }
  };
  await Promise.all(Array.from({ length: Math.min(PARALLEL, todo.length) }, worker));

  const all = todo.flatMap((r) => perFile.get(r.id));
  const covered = new Set(all.filter((s) => s.type === 'play').map((s) => s.level_guess));
  for (let k = 1; k <= LEVELS; k++) {
    if (covered.has(k)) continue;
    all.push({
      id: '-', file: '-', seg_no: 0, type: 'missing', t_start_ms: '', t_end_ms: '', level_guess: k,
      notes: NIGHT_MISSING.has(k) ? 'night level, no footage in inventory' : 'no play segment found: unclear',
    });
  }
  const cols = ['id', 'file', 'seg_no', 'type', 't_start_ms', 't_end_ms', 'level_guess', 'notes'];
  const text = [cols.join('\t'), ...all.map((s) => cols.map((c) => s[c]).join('\t'))].join('\n') + '\n';
  await writeFile(join(YT, 'segments.tsv'), text);

  const count = (t) => all.filter((s) => s.type === t).length;
  const playLevels = [...covered].sort((a, b) => a - b);
  console.log(`types: play ${count('play')}, banner ${count('banner')}, intro ${count('intro')}, outro ${count('outro')}, gap ${count('gap')}, missing ${count('missing')}`);
  console.log(`levels with a play segment: ${playLevels.length} (${playLevels.join(' ')})`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  main().catch((e) => {
    console.error(e.message);
    process.exitCode = 2;
  });
}
