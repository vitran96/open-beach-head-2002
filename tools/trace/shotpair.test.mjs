// node --test tools/trace/shotpair.test.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import path from 'node:path';
import zlib from 'node:zlib';
import { parseArgs, parseSize, resolveOutPaths, diffShotBuffers, diffShotFiles, normalizeBatchEntries, stepsToOursSteps, applyInputSchedule, root } from './shotpair.mjs';
import { compileInputSchedule } from './input.mjs';
import { MENU_STEPS, EXTRA_SETS, assertCapturedPngValid } from '../wine-ref/menu-shots.mjs';

// Minimal 8-bit RGB/RGBA PNG encoder for synthetic pixel fixtures (matches scripts/png.mjs decodePng).
const CRC_TAB = Uint32Array.from({ length: 256 }, (_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
  return c >>> 0;
});
function crc32(buf) {
  let c = 0xffffffff;
  for (const b of buf) c = CRC_TAB[(c ^ b) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}
function chunk(type, data) {
  const b = Buffer.alloc(12 + data.length);
  b.writeUInt32BE(data.length, 0);
  b.write(type, 4, 'latin1');
  data.copy(b, 8);
  b.writeUInt32BE(crc32(b.subarray(4, 8 + data.length)), 8 + data.length);
  return b;
}
function makePng(w, h, pixels, rgba = false) {
  const bpp = rgba ? 4 : 3, stride = w * bpp, raw = Buffer.alloc(h * (stride + 1));
  for (let y = 0; y < h; y++) {
    raw[y * (stride + 1)] = 0; // filter None
    for (let x = 0; x < w; x++) {
      const [r, g, b, a = 255] = pixels(x, y), o = y * (stride + 1) + 1 + x * bpp;
      raw[o] = r; raw[o + 1] = g; raw[o + 2] = b;
      if (rgba) raw[o + 3] = a;
    }
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; ihdr[9] = rgba ? 6 : 2;
  return Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw)),
    chunk('IEND', Buffer.alloc(0)),
  ]);
}

test('parseArgs handles defaults, camera/ui options, and rejects bad inputs', () => {
  const d = parseArgs(['--level', '9']);
  assert.equal(d.level, 9);
  assert.equal(d.seed, 1);
  assert.equal(d.tick, 60);
  assert.deepEqual(d.size, { w: 800, h: 600, text: '800x600' });
  assert.equal(d.dx, 0);
  assert.equal(d.dy, 0);
  assert.equal(d.aimTicks, 0);
  assert.equal(d.out, 'out/shotpair/lvl9-s1-t60');

  const cam = parseArgs(['--level', '22', '--seed', '3', '--tick', '120', '--dx', '40', '--dy', '-10']);
  assert.equal(cam.aimTicks, 120);
  const camPart = parseArgs(['--level', '22', '--tick', '120', '--dx', '40', '--aim-ticks', '15', '--reuse-orig']);
  assert.equal(camPart.aimTicks, 15);
  assert.equal(camPart.reuseOrig, true);

  const ui = parseArgs(['--ui', 'main', '--size', '1280x720']);
  assert.equal(ui.level, null);
  assert.equal(ui.ui, 'main');
  assert.equal(ui.out, 'out/shotpair/ui-main');

  assert.throws(() => parseArgs([]), /missing --level/);
  assert.throws(() => parseArgs(['--level', '0']), /out of range/);
  assert.throws(() => parseArgs(['--level', '1', '--tick', '-1']), /out of range/);
  assert.throws(() => parseArgs(['--level', '1', '--size', '1280x720']), /4:3/);
  assert.throws(() => parseSize('320x240'), />= 640x480/);
  assert.throws(() => parseArgs(['--level', '1', '--dx', '500']), /out of range/);
  assert.throws(() => parseArgs(['--level', '1', '--tick', '5', '--aim-ticks', '6']), /out of range/);
  assert.throws(() => parseArgs(['--level', '1', '--bogus', '1']), /unknown option/);
  assert.throws(() => parseArgs(['--level']), /missing value/);
});

test('resolveOutPaths keeps artifacts strictly under out/ and produces ctl-safe relative paths', () => {
  const p = resolveOutPaths('out/shotpair/lvl1-s1-t60');
  assert.equal(p.dirRel, 'out/shotpair/lvl1-s1-t60');
  assert.equal(p.oursRel, 'out/shotpair/lvl1-s1-t60/ours.png');
  assert.ok(p.origPath.startsWith(path.join(root, 'out')));
  assert.ok(p.oursPath.startsWith(path.join(root, 'out')));

  for (const bad of ['out', '.', '../x', 'out/../x', '/tmp/shotpair', 'src/shotpair']) {
    assert.throws(() => resolveOutPaths(bad), /under out\//, `expected reject for ${bad}`);
  }
});

test('diffShotBuffers and diffShotFiles compute pngDiff scores on synthetic PNGs', () => {
  const base = makePng(2, 2, () => [100, 120, 140]);
  const same = makePng(2, 2, () => [100, 120, 140], true); // RGB vs RGBA
  assert.deepEqual(diffShotBuffers(base, same), {
    diff: 0, diffPct: 0, sizeMatch: true,
    orig: { w: 2, h: 2, bpp: 3 }, ours: { w: 2, h: 2, bpp: 4 },
  });

  const withinTol = makePng(2, 2, () => [124, 100, 140]); // delta 24 is within tolerance
  assert.equal(diffShotBuffers(base, withinTol).diff, 0);

  const oneBad = makePng(2, 2, (x, y) => (x === 0 && y === 0 ? [125, 120, 140] : [100, 120, 140]));
  const r = diffShotBuffers(base, oneBad);
  assert.equal(r.diff, 0.25);
  assert.equal(r.diffPct, 25);
  assert.equal(r.sizeMatch, true);

  const otherSize = makePng(4, 2, () => [100, 120, 140]);
  const rs = diffShotBuffers(base, otherSize);
  assert.equal(rs.diff, 1);
  assert.equal(rs.diffPct, 100);
  assert.equal(rs.sizeMatch, false);

  const dir = mkdtempSync(path.join(tmpdir(), 'shotpair-test-'));
  try {
    const f1 = path.join(dir, 'orig.png'), f2 = path.join(dir, 'ours.png');
    writeFileSync(f1, base);
    writeFileSync(f2, oneBad);
    assert.deepEqual(diffShotFiles(f1, f2), r);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test('probe and shotpair CLI reject invalid args without launching Wine or obh', () => {
  const probeBadTick = spawnSync(process.execPath, [path.join(root, 'tools/bh2-probe/run.mjs'), '--level', '1', '--ticks', '10', '--shot', '10'], { encoding: 'utf8' });
  assert.equal(probeBadTick.status, 2);
  assert.match(probeBadTick.stderr, /usage:/);

  const probeBadArg = spawnSync(process.execPath, [path.join(root, 'tools/bh2-probe/run.mjs'), '--level', '1', '--shot-tick', 'abc'], { encoding: 'utf8' });
  assert.equal(probeBadArg.status, 2);

  const spBadOut = spawnSync(process.execPath, [path.join(root, 'tools/trace/shotpair.mjs'), '--level', '1', '--out', '../bad'], { encoding: 'utf8' });
  assert.equal(spBadOut.status, 2);
  assert.match(spBadOut.stderr, /under out\//);

  const probeC = readFileSync(path.join(root, 'tools/bh2-probe/probe.c'), 'utf8');
  const runJs = readFileSync(path.join(root, 'tools/bh2-probe/run.mjs'), 'utf8');
  assert.match(probeC, /BH_PROBE_SHOT_TICK/);
  assert.match(probeC, /shot\.ready/);
  assert.match(probeC, /shot\.done/);
  assert.match(runJs, /BH_PROBE_SHOT_TICK/);
});

test('parseArgs supports --input and --batch, and scripts/trace/shot-pairs.json covers B5 rows', () => {
  const inp = parseArgs(['--level', '3', '--tick', '1600', '--input', 'scripts/trace/in.json']);
  assert.equal(inp.input, 'scripts/trace/in.json');
  const batch = parseArgs(['--batch', 'scripts/trace/shot-pairs.json', '--reuse-orig', '--out', 'out/trace/b5.json']);
  assert.equal(batch.batch, 'scripts/trace/shot-pairs.json');
  assert.equal(batch.reuseOrig, true);

  const sched = compileInputSchedule(30, {
    ticks: 30,
    events: [{ tick: 10, lbutton: 1, dy: 70, duration: 3 }, { tick: 12, key: '=' }],
  });
  assert.deepEqual([...sched.fireTicks], [10, 11, 12]);
  assert.deepEqual(sched.aimAtTick.get(10), { dx: 0, dy: 70 });
  assert.deepEqual(sched.keysAtTick.get(12), ['clear_enemy']);

  const raw = JSON.parse(readFileSync(path.join(root, 'scripts/trace/shot-pairs.json'), 'utf8'));
  const entries = normalizeBatchEntries(raw, { reuseOrig: true });
  const covered = new Set(entries.flatMap((e) => e.rows));
  for (const row of ['VIS-05', 'VIS-06', 'VIS-07', 'VIS-08', 'VIS-09', 'VIS-10', 'VIS-11', 'VIS-12', 'VIS-13', 'VIS-16', 'VIS-18', 'VIS-19', 'VIS-20', 'VIS-21', 'VIS-22', 'VIS-24', 'NGT-04', 'NGT-05', 'WPN-04']) {
    assert.ok(covered.has(row), `shot-pairs.json missing row ${row}`);
  }
});

test('applyInputSchedule holds dy through final tick so pitch moves -dy*0.2 deg like BH2.exe', async () => {
  // Simulates BH2.exe (0x401a05, 0x43a018 = 0.2) and src/engine/input.c:70 + src/game/game.c:428.
  let oy = 0, lastOy = 0, pitch = 0;
  const calls = [];
  const call = async (cmd, args) => {
    calls.push({ cmd, args });
    if (cmd === 'input' && args['game.aim_y'] !== undefined) oy = args['game.aim_y'];
    if (cmd === 'step') {
      const dy = oy - lastOy;
      lastOy = oy;
      pitch = Math.max(-25, Math.min(80, pitch - dy * 0.2));
    }
  };
  await applyInputSchedule(call, 20, { ticks: 21, events: [{ tick: 0, dy: 110, duration: 21 }] });
  assert.equal(pitch, -22);
  assert.equal(calls.filter((c) => c.cmd === 'step').length, 20);
  // Zero-duration tail must not emit a reset to 0 on tick 19.
  const lastInput = calls.filter((c) => c.cmd === 'input').at(-1);
  assert.equal(lastInput.args['game.aim_y'], 110);
});

test('applyInputSchedule gives BH2I row N to the step that yields record N (w4-ch53-ramp yaw off by one tick)', async () => {
  let aim = 0; const seen = [];
  const call = async (cmd, args) => {
    if (cmd === 'input' && args['game.aim_x'] !== undefined) aim = args['game.aim_x'];
    if (cmd === 'step') seen.push(aim);   // aim held for the step that yields record seen.length
  };
  await applyInputSchedule(call, 10, { ticks: 11, events: [{ tick: 5, dx: 7, duration: 3 }] });
  assert.deepEqual(seen, [0, 0, 0, 0, 7, 7, 7, 0, 0, 0]);   // rows 5..7 -> steps 4..6
  assert.equal(seen[4], 7);   // step 4 yields record 5 = first row of the event
  assert.equal(seen[7], 0);
});

test('scripts/trace/ui-pairs.json aligns with MENU_STEPS front-end captures', () => {
  const shots = new Set(MENU_STEPS.filter((s) => s.shot).map((s) => `out/ref/menu-shots/${s.shot}`));
  for (const [set, dir] of [['intro', 'menu-shots-intro'], ['introblank', 'menu-shots-introblank'], ['trans', 'menu-shots-trans'], ['play', 'menu-shots-play'], ['menuhover', 'menuhover'], ['menupick', 'menupick'], ['menuback', 'menuback']]) {
    for (const st of EXTRA_SETS[set]) if (st.shot) shots.add(`out/ref/${dir}/${st.shot}`);
  }
  const uiRaw = JSON.parse(readFileSync(path.join(root, 'scripts/trace/ui-pairs.json'), 'utf8'));
  const uiEntries = normalizeBatchEntries(uiRaw);
  assert.equal(uiEntries.length, 29 + 13 + 3 + 5 + 11 + 15 + 8);   // + 5 title hover + 11 weapdata (W2-T2, out/ref/wine-b) + 15 hover and picked states + 8 by real clicks
  for (const e of uiEntries) {
    assert.ok(e.ui, `missing ui screen on ${e.name}`);
    assert.equal(e.size.text, '640x480');
    assert.ok(shots.has(e.origPng) || /^out\/ref\/menu-shots-trans\/rec\/f\d{3}\.png$/.test(e.origPng) || e.origPng.startsWith('out/ref/ui15/') || e.origPng.startsWith('out/ref/ui-more/') || e.origPng.startsWith('out/ref/wine-b/'), `${e.origPng} not produced by MENU_STEPS`);
  }
});

test('--mask ignores differing pixels inside mask and still fails outside', () => {
  const m = parseArgs(['--level', '1', '--mask', '1,1,2,2']).mask;
  assert.deepEqual(m, { x: 1, y: 1, w: 2, h: 2 });
  assert.throws(() => parseArgs(['--level', '1', '--mask', '1,2,3']), /bad --mask/);
  assert.throws(() => parseArgs(['--level', '1', '--mask', '1,2,0,3']), /w,h > 0/);

  const base = makePng(4, 4, () => [100, 120, 140]);
  const inMask = makePng(4, 4, (x, y) => (x >= 1 && x < 3 && y >= 1 && y < 3 ? [255, 0, 0] : [100, 120, 140]));
  assert.ok(diffShotBuffers(base, inMask).diff > 0);
  assert.equal(diffShotBuffers(base, inMask, m).diff, 0);

  const outMask = makePng(4, 4, (x, y) => (x === 0 && y === 0 ? [255, 0, 0] : [100, 120, 140]));
  const r = diffShotBuffers(base, outMask, m);
  assert.equal(r.diff, 1 / 12);
  assert.equal(r.diffPct, 8.33);

  const [b] = normalizeBatchEntries([{ name: 'm', ui: 'weapons', mask: '80,115,310,205' }]);
  assert.deepEqual(b.mask, { x: 80, y: 115, w: 310, h: 205 });
});

test('stepsToOursSteps maps click, key, wait frames and sleep to control-channel calls', () => {
  assert.deepEqual(stepsToOursSteps([
    { click: [559, 241] }, { sleepMs: 2500 }, { key: 'escape' }, { key: 'enter', action: 'down' }, { wait: 30 },
  ]), [
    { cmd: 'mouse', args: { x: 559, y: 241 } }, { sleepMs: 150 }, { cmd: 'mouse', args: { x: 559, y: 241, action: 'press' } },
    { sleepMs: 2500 }, { cmd: 'key', args: { key: 'escape' } },
    { cmd: 'key', args: { key: 'enter', action: 'down' } }, { cmd: 'step', args: { n: 30 } },
  ]);
  assert.throws(() => stepsToOursSteps([{ click: [1, 2] }, { foo: 1 }]), /steps\[1\] needs/);
  const [e] = normalizeBatchEntries([{ name: 'x', ui: 'credits', steps: [{ click: [559, 241] }] }]);
  assert.equal(e.oursSteps.length, 3);
});

test('assertCapturedPngValid rejects single-colour and black+cursor captures, accepts real scenes', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'menu-guard-'));
  try {
    const solid = path.join(dir, 'solid.png');
    const cursorOnly = path.join(dir, 'cursor.png');
    const scene = path.join(dir, 'scene.png');
    writeFileSync(solid, makePng(32, 32, () => [0, 0, 0]));
    writeFileSync(cursorOnly, makePng(32, 32, (x, y) => (x === 16 && y === 16 ? [255, 255, 255] : [0, 0, 0])));
    writeFileSync(scene, makePng(32, 32, (x, y) => [40, (x * 7) & 255, (y * 7) & 255]));
    assert.throws(() => assertCapturedPngValid(solid, 'solid.png'), /all one colour/);
    assert.throws(() => assertCapturedPngValid(cursorOnly, 'cursor.png'), /blank\/black/);
    const s = assertCapturedPngValid(scene, 'scene.png');
    assert.equal(s.uniform, false);
    assert.ok(s.mean1000 > 1.5);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test('a batch entry takes its level and input from a lockstep scenario', () => {
  const [e] = normalizeBatchEntries([{ name: 'x', scenario: 'wpn-missile-jet', seed: 1, tick: 200 }]);
  assert.equal(e.level, 89);
  assert.equal(e.scenario, 'wpn-missile-jet');
  assert.ok(e.inputSpec.events.some((v) => v.key === 'm'));
  assert.throws(() => normalizeBatchEntries([{ scenario: 'nope' }]), /unknown scenario/);
});
