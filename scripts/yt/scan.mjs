#!/usr/bin/env node
// Scan third-party playthroughs (ids from out/analysis/yt/inventory.tsv) into
// per-frame crop statistics and per-minute loudness. Nothing is saved as an image.
// Usage: node scripts/yt/scan.mjs Y05|ALL [--out out/analysis/yt/scan]
// Crops are in the 1280x718 reference frame, see spec/analysis/youtube-survey.md section 4.
import { execFile } from 'node:child_process';
import { mkdir, readFile, rm, writeFile } from 'node:fs/promises';
import { dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { promisify } from 'node:util';

const exec = promisify(execFile);
export const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..');
const VIDEO_DIR = join(ROOT, 'out', 'youtube-video-all-level');
const INVENTORY = join(ROOT, 'out', 'analysis', 'yt', 'inventory.tsv');
const PARALLEL = 2; // files at once; each file runs one ffmpeg video pass

const CROP = {
  banner: '160:16:560:352', // NEXT LEVEL box
  hud: '160:16:14:10', // SHIELD bar: green, so U and V both sit below the grey level
  level: '200:34:540:0', // "Level N" box
};

// Banner is on while the box is dark (min luma < 60) and holds white text (max > 200).
export const bannerOn = (r) => r.banner_ymin < 60 && r.banner_ymax > 200;

// Turns rows sorted by t_ms into runs of frames where isOn(row) holds.
// A run ends at the first off frame (or one frame after the last row).
export function runs(rows, isOn = bannerOn) {
  const out = [];
  const step = rows.length > 1 ? rows[1].t_ms - rows[0].t_ms : 0;
  for (let i = 0; i < rows.length; i++) {
    if (!isOn(rows[i])) continue;
    let j = i;
    while (j + 1 < rows.length && isOn(rows[j + 1])) j++;
    const end_ms = j + 1 < rows.length ? rows[j + 1].t_ms : rows[j].t_ms + step;
    out.push({ start_ms: rows[i].t_ms, end_ms, length_ms: end_ms - rows[i].t_ms, frames: j - i + 1 });
    i = j;
  }
  return out;
}

// Header line, then tab-separated rows. Numeric-looking cells become numbers.
export function parseTsv(text) {
  const [head, ...lines] = text.trim().split('\n');
  const cols = head.split('\t');
  return lines.map((line) =>
    Object.fromEntries(
      line.split('\t').map((v, i) => [cols[i], v !== '' && !Number.isNaN(Number(v)) ? Number(v) : v]),
    ),
  );
}

// ffmpeg metadata=mode=print output: one "frame:" line per frame, then signalstats keys.
export function parseMetadata(text) {
  const frames = [];
  for (const line of text.split('\n')) {
    const f = line.match(/^frame:\d+\s+pts:\S+\s+pts_time:([\d.]+)/);
    if (f) frames.push({ t_ms: Math.round(Number(f[1]) * 1000), s: {} });
    const m = line.match(/^lavfi\.signalstats\.(\w+)=([\d.]+)/);
    if (m && frames.length) frames.at(-1).s[m[1]] = Number(m[2]);
  }
  return frames;
}

async function scanVideo(file, tmpRel) {
  const graph = [
    '[0:v]scale=1280:718,split=4[a][b][c][d]',
    `[a]crop=${CROP.banner},signalstats,metadata=mode=print:file=${tmpRel}/banner.txt[ao]`,
    `[b]crop=${CROP.hud},signalstats,metadata=mode=print:file=${tmpRel}/hud.txt[bo]`,
    `[c]crop=${CROP.level},signalstats,metadata=mode=print:file=${tmpRel}/level.txt[co]`,
    `[d]tblend=all_mode=difference,signalstats,metadata=mode=print:file=${tmpRel}/diff.txt[do]`,
  ].join(';');
  const args = ['-hide_banner', '-nostats', '-v', 'error', '-i', file, '-an', '-filter_complex', graph];
  for (const o of ['ao', 'bo', 'co', 'do']) args.push('-map', `[${o}]`, '-f', 'null', '-');
  await exec('ffmpeg', args, { cwd: ROOT, maxBuffer: 1 << 24 });
  const [banner, hud, level, diff] = await Promise.all(
    ['banner', 'hud', 'level', 'diff'].map(async (n) => parseMetadata(await readFile(join(ROOT, tmpRel, `${n}.txt`), 'utf8'))),
  );
  if (hud.length !== banner.length || level.length !== banner.length) throw new Error('frame counts differ between crops');
  const dByT = new Map(diff.map((d) => [d.t_ms, d.s.YAVG]));
  return banner.map((b, i) => ({
    frame: i,
    t_ms: b.t_ms,
    banner_luma: b.s.YAVG,
    banner_ymin: b.s.YMIN,
    banner_ymax: b.s.YMAX,
    hud_present: hud[i].s.UAVG < 112 && hud[i].s.VAVG < 112 ? 1 : 0,
    level_box_luma: level[i].s.YAVG,
    frame_diff: dByT.get(b.t_ms) ?? '',
  }));
}

async function scanAudio(file) {
  const { stdout } = await exec('ffprobe', ['-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', file]);
  const duration = Number(stdout.trim());
  const rows = [];
  for (let m = 0; m * 60 < duration; m++) {
    const { stderr } = await exec(
      'ffmpeg',
      ['-hide_banner', '-nostats', '-ss', String(m * 60), '-t', '60', '-i', file, '-vn', '-af', 'volumedetect', '-f', 'null', '-'],
      { cwd: ROOT, maxBuffer: 1 << 24 },
    );
    const mv = stderr.match(/mean_volume:\s*(-?[\d.]+) dB/);
    rows.push({ minute: m, t_ms: m * 60000, mean_volume_db: mv ? Number(mv[1]) : '' });
  }
  return rows;
}

const toTsv = (rows) => {
  const cols = Object.keys(rows[0]);
  return [cols.join('\t'), ...rows.map((r) => cols.map((c) => r[c]).join('\t'))].join('\n') + '\n';
};

async function scanFile(row, outDir) {
  const file = resolve(VIDEO_DIR, row.file);
  const tmpAbs = join(outDir, `${row.id}.tmp`);
  await mkdir(tmpAbs, { recursive: true });
  const rows = await scanVideo(file, relative(ROOT, tmpAbs));
  await rm(tmpAbs, { recursive: true, force: true });
  await writeFile(join(outDir, `${row.id}.tsv`), toTsv(rows));
  const audio = await scanAudio(file);
  await writeFile(join(outDir, `${row.id}.audio.tsv`), toTsv(audio));
  return rows;
}

async function main(argv) {
  const [target, ...rest] = argv;
  const flag = rest.indexOf('--out');
  const outDir = resolve(ROOT, flag >= 0 ? rest[flag + 1] : 'out/analysis/yt/scan');
  const inventory = parseTsv(await readFile(INVENTORY, 'utf8'));
  const todo = target === 'ALL' ? inventory : inventory.filter((r) => r.id === target);
  if (!todo.length) throw new Error(`usage: scan.mjs Y01..Y36|ALL [--out dir] (got ${target})`);
  await mkdir(outDir, { recursive: true });
  const failed = [];
  let next = 0;
  const t0 = Date.now();
  const worker = async () => {
    while (next < todo.length) {
      const row = todo[next++];
      const f0 = Date.now();
      try {
        const rows = await scanFile(row, outDir);
        const banners = runs(rows).filter((r) => r.length_ms >= 3000 && r.length_ms <= 7000);
        const s = banners.map((r) => `t=${(r.start_ms / 1000).toFixed(1)} len=${(r.length_ms / 1000).toFixed(3)}s`).join('; ');
        console.log(`${row.id} ok ${((Date.now() - f0) / 1000).toFixed(1)}s frames=${rows.length} banner-like runs: ${s || 'none'}`);
      } catch (e) {
        failed.push(row.id);
        console.error(`${row.id} FAILED: ${(e.stderr || e.message).trim().split('\n').at(-1)}`);
      }
    }
  };
  await Promise.all(Array.from({ length: Math.min(PARALLEL, todo.length) }, worker));
  console.log(`done ${todo.length - failed.length}/${todo.length} in ${((Date.now() - t0) / 1000).toFixed(1)}s` + (failed.length ? `; failed: ${failed.join(' ')}` : ''));
  if (failed.length) process.exitCode = 1;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  main(process.argv.slice(2)).catch((e) => {
    console.error(e.message);
    process.exitCode = 2;
  });
}
