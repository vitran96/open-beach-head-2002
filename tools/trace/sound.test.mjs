import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  SOUND_MAGIC, SOUND_VERSION, SOUND_RECORD_SIZE, SOUND_OP, SOUND_SLOTS, LOOP_GROUPS,
  slotInfo, origEventOf, oursWavOf, parseSoundBin, diffSoundEvents,
  oursLoopVols, compareEngineLoops,
  summarizeVoices, compareVoiceWindows, summarizeSetVol, summarizeAudRows, formatSoundReport, parseArgs, DEFAULT_SUITE, finalRngStep,
} from './sound.mjs';

test('finalRngStep reads rng after ticks-1 steps, like the last ticks.bin record', () => {
  assert.equal(finalRngStep(120), 119);
  assert.equal(finalRngStep(1), 0);
});

function makeSoundBin(records) {
  const buf = Buffer.alloc(8 + records.length * SOUND_RECORD_SIZE);
  buf.write(SOUND_MAGIC, 0, 'ascii');
  buf.writeUInt32LE(SOUND_VERSION, 4);
  records.forEach((r, i) => {
    const off = 8 + i * SOUND_RECORD_SIZE;
    buf.writeUInt32LE(r.tick >>> 0, off);
    buf.writeInt32LE(r.slot | 0, off + 4);
    buf.writeUInt32LE((r.op ?? SOUND_OP.PLAY) >>> 0, off + 8);
    buf.writeUInt32LE((r.flags ?? 0) >>> 0, off + 12);
    buf.writeInt32LE(r.volume ?? 0, off + 16);
    buf.writeUInt32LE((r.caller ?? 0) >>> 0, off + 20);
  });
  return buf;
}

test('SOUND_SLOTS covers slots 0..66 contiguously without overlap', () => {
  const seen = [];
  for (let s = 0; s <= 66; s++) {
    const hits = SOUND_SLOTS.filter((r) => s >= r.lo && s <= r.hi);
    assert.equal(hits.length, 1, `slot ${s} expected 1 entry, got ${hits.length}`);
    seen.push(slotInfo(s));
  }
  assert.equal(seen.length, 67);
  assert.equal(slotInfo(67), null);
});

test('parseSoundBin decodes records and rejects invalid headers', () => {
  const buf = makeSoundBin([
    { tick: 6, slot: 10, op: SOUND_OP.PLAY, flags: 0, volume: 0, caller: 0x41f49c },
    { tick: 20, slot: 62, op: SOUND_OP.SETVOL, flags: 0, volume: -450, caller: 0x40c1e1 },
    { tick: 20, slot: 62, op: SOUND_OP.PLAY, flags: 0, volume: -450, caller: 0x40c1f8 },
  ]);
  const parsed = parseSoundBin(buf);
  assert.equal(parsed.version, 1);
  assert.equal(parsed.records.length, 3);
  assert.deepEqual(parsed.records[0], { tick: 6, slot: 10, op: 1, flags: 0, volume: 0, caller: 0x41f49c });
  assert.deepEqual(parsed.records[1], { tick: 20, slot: 62, op: 2, flags: 0, volume: -450, caller: 0x40c1e1 });

  assert.throws(() => parseSoundBin(Buffer.alloc(4)), /too short/);
  const badMagic = Buffer.from(buf);
  badMagic.write('NOPE', 0, 'ascii');
  assert.throws(() => parseSoundBin(badMagic), /bad sound\.bin magic/);
});

test('origEventOf and oursWavOf map weapon, armour, flare, and soldead variants', () => {
  assert.equal(origEventOf({ slot: 0, caller: 0x41efa3 }).wav, 'AntiAir.wav');
  assert.equal(origEventOf({ slot: 10, caller: 0x41f49c }).wav, 'MachineGun.wav');
  assert.equal(origEventOf({ slot: 40, caller: 0x42036f }).event, 'snd_missile');
  assert.equal(origEventOf({ slot: 41, caller: 0x4205bc }).event, 'snd_flare');
  assert.equal(origEventOf({ slot: 32, caller: 0x4121c1 }).wav, 'Ricocht3.wav');
  assert.equal(origEventOf({ slot: 33, caller: 0x4121da }).wav, 'Ricocht3.wav');

  assert.equal(oursWavOf('snd_mg', 0), 'AntiAir.wav');
  assert.equal(oursWavOf('snd_mg', 1), 'MachineGun.wav');
  assert.equal(oursWavOf('snd_armour', 6), 'Ricocht3.wav');
  assert.equal(oursWavOf('snd_armour', 7), 'Ricocht3.wav');
  assert.equal(oursWavOf('snd_soldead', 2), 'Soldead3.wav');
  assert.equal(oursWavOf('snd_flare', 0), 'Missile.wav');
});

test('diffSoundEvents matches per-tick one-shots and ignores loop ops', () => {
  const orig = parseSoundBin(makeSoundBin([
    { tick: 6, slot: 10, op: SOUND_OP.PLAY, flags: 0, caller: 0x41f49c },
    { tick: 10, slot: 21, op: SOUND_OP.SETVOL, flags: 0, volume: -3200, caller: 0x424d58 },
    { tick: 10, slot: 21, op: SOUND_OP.PLAY, flags: 1, volume: -3200, caller: 0x424d78 }, // loop Play ignored
    { tick: 10, slot: 34, op: SOUND_OP.PLAY, flags: 0, caller: 0x420106 },
    { tick: 10, slot: 42, op: SOUND_OP.PLAY, flags: 0, caller: 0x41fc1e },
    { tick: 15, slot: 41, op: SOUND_OP.PLAY, flags: 0, caller: 0x4205bc }, // flare caller
    { tick: 18, slot: 33, op: SOUND_OP.PLAY, flags: 0, caller: 0x4121da }, // Ricocht3
    { tick: 20, slot: 64, op: SOUND_OP.PLAY, flags: 0, volume: -500, caller: 0x416689 },
  ]));
  const ours = [
    { tick: 6, type: 'snd_mg', arg: 1 },
    { tick: 10, type: 'snd_cannon', arg: 0 }, // reversed order on same tick
    { tick: 10, type: 'snd_pistol', arg: 0 },
    { tick: 15, type: 'snd_flare', arg: 0 },
    { tick: 18, type: 'snd_armour', arg: 7 },
    { tick: 20, type: 'snd_soldead', arg: 1 },
  ];
  const d = diffSoundEvents(orig, ours, { ticks: 25 });
  assert.equal(d.ok, true);
  assert.equal(d.origCount, 6);
  assert.equal(d.oursCount, 6);
  assert.equal(d.matchedCount, 6);
  assert.equal(d.diffs.length, 0);
});

test('diffSoundEvents catches missing, extra, wav variant, and explosion bin diffs', () => {
  const orig = parseSoundBin(makeSoundBin([
    { tick: 5, slot: 0, op: SOUND_OP.PLAY, flags: 0, caller: 0x41efa3 },  // AntiAir
    { tick: 8, slot: 54, op: SOUND_OP.PLAY, flags: 0, caller: 0x417da1 }, // ExMuffle
    { tick: 12, slot: 64, op: SOUND_OP.PLAY, flags: 0, volume: -500, caller: 0x416689 }, // Soldead2
  ]));
  const ours = [
    { tick: 5, type: 'snd_mg', arg: 1 },       // MachineGun != AntiAir
    { tick: 8, type: 'snd_exclose', arg: 0 },  // ExClose != ExMuffle
    { tick: 12, type: 'snd_soldead', arg: 0 }, // Soldead1 != Soldead2
    { tick: 14, type: 'snd_pistol', arg: 0 },  // extra
  ];
  const d = diffSoundEvents(orig, ours, { ticks: 20 });
  assert.equal(d.ok, false);
  assert.equal(d.matchedCount, 0);
  assert.equal(d.diffs.length, 4);
  assert.deepEqual(d.diffs.map((x) => x.tick), [5, 8, 12, 14]);
});

test('summarizeAudRows and formatSoundReport render AUD-01..15', () => {
  const orig = parseSoundBin(makeSoundBin([
    { tick: 6, slot: 10, op: SOUND_OP.PLAY, flags: 0, caller: 0x41f49c },
    { tick: 9, slot: 21, op: SOUND_OP.PLAY, flags: 1, volume: -4000, caller: 0x424d78 },
    { tick: 12, slot: 42, op: SOUND_OP.PLAY, flags: 0, caller: 0x41fc1e },
    { tick: 14, slot: 20, op: SOUND_OP.STOP, flags: 0, caller: 0x4017a4 }, // S mute
    { tick: 15, slot: 20, op: SOUND_OP.STOP, flags: 0, caller: 0x40170a }, // P pause
  ]));
  const ours = [
    { tick: 6, type: 'snd_mg', arg: 1 },
    { tick: 12, type: 'snd_cannon', arg: 0 },
    { tick: 14, type: 'snd_mg', arg: 1 }, // ours still emits EV_SND_MG under mute
  ];
  const diff = diffSoundEvents(orig, ours, { ticks: 20 });
  const runs = [{ name: 'smoke', level: 1, seed: 1, ticks: 20, origRecords: orig.records, oursEvents: ours, diff }];
  const rows = summarizeAudRows(runs);
  assert.equal(rows.length, 15);
  assert.equal(rows[0].id, 'AUD-01');
  assert.equal(rows[14].id, 'AUD-15');
  assert.equal(rows.find((r) => r.id === 'AUD-09').result, 'DIFF');
  assert.equal(rows.find((r) => r.id === 'AUD-05').result, 'traced (orig only)');
  assert.equal(rows.find((r) => r.id === 'AUD-11').result, 'DIFF');
  assert.equal(rows.find((r) => r.id === 'AUD-12').result, 'traced (orig)');
  const md = formatSoundReport(runs, rows);
  assert.match(md, /\| AUD-09 \|/);
  assert.match(md, /Truck\.wav/);
});

test('parseArgs validates cli flags', () => {
  const p = parseArgs(['--level', '24', '--seed', '3', '--ticks', '300', '--run', 'r1']);
  assert.deepEqual(p, { batch: false, level: 24, seed: 3, ticks: 300, input: undefined, run: 'r1', orig: undefined, ours: undefined, out: undefined });
  assert.equal(parseArgs(['--level', '1', '--ours', 'out/x/ours.json']).ours, 'out/x/ours.json');
  assert.equal(parseArgs(['--out', 'spec/analysis/trace-sound.md']).batch, true);
  assert.throws(() => parseArgs(['--level', '0']), /invalid level/);
});

test('summarizeVoices, summarizeSetVol, and B4 AUD rows report variants, muted combat, P pause, and SetVolume', () => {
  const recs = parseSoundBin(makeSoundBin([
    { tick: 2, slot: 0, op: SOUND_OP.PLAY, flags: 0, caller: 0x41efa3 },
    { tick: 3, slot: 1, op: SOUND_OP.PLAY, flags: 0, caller: 0x41efa3 },
    { tick: 4, slot: 20, op: SOUND_OP.SETVOL, flags: 0, volume: -1200, caller: 0x424bfd },
    { tick: 5, slot: 20, op: SOUND_OP.SETVOL, flags: 0, volume: -400, caller: 0x424bfd },
    { tick: 6, slot: 62, op: SOUND_OP.SETVOL, flags: 0, volume: -184, caller: 0x40c1e1 },
    { tick: 6, slot: 62, op: SOUND_OP.PLAY, flags: 0, volume: -184, caller: 0x40c1f8 },
    { tick: 7, slot: 63, op: SOUND_OP.PLAY, flags: 0, volume: -1500, caller: 0x41666d },
    { tick: 8, slot: 66, op: SOUND_OP.PLAY, flags: 0, volume: -500, caller: 0x4166b8 },
    { tick: 9, slot: 20, op: SOUND_OP.STOP, flags: 0, caller: 0x40170a },
  ])).records;
  const v = summarizeVoices(recs);
  assert.equal(v.observedTotal, 6);
  assert.equal(v.totalSlots, 67);
  assert.equal(v.groups.find((g) => g.wav === 'AntiAir.wav').observed, 2);

  const sv = summarizeSetVol(recs);
  assert.deepEqual(sv.setVols.find((x) => x.slot === 20), { slot: 20, wav: 'Tank.wav', count: 2, min: -1200, max: -400 });
  assert.deepEqual(sv.setVols.find((x) => x.slot === 62), { slot: 62, wav: 'ExBig.wav', count: 1, min: -184, max: -184 });
  assert.equal(sv.soldead.length, 2);

  const oursSol = [
    { tick: 2, type: 'snd_mg', arg: 0 },
    { tick: 3, type: 'snd_mg', arg: 0 },
    { tick: 6, type: 'snd_crash', arg: 0 },
    { tick: 7, type: 'snd_soldead', arg: 0 },
    { tick: 8, type: 'snd_soldead', arg: 3 },
  ];
  const mutedOrig = parseSoundBin(makeSoundBin([
    { tick: 1, slot: 20, op: SOUND_OP.STOP, flags: 0, caller: 0x4017a4 },
  ])).records;
  const rows = summarizeAudRows([
    { name: 'sol', level: 3, seed: 2, ticks: 20, origRecords: recs, oursEvents: oursSol, diff: diffSoundEvents(recs, oursSol) },
    { name: 'snd-l4-combat-muted', level: 4, seed: 1, ticks: 1000, muted: true, origRecords: mutedOrig, oursEvents: [], origFinalRng: 12345, oursFinalRng: 12345, diff: diffSoundEvents(mutedOrig, []) },
  ]);
  assert.match(rows.find((r) => r.id === 'AUD-03').detail, /6\/67 slots.*AntiAir 2\/10/);
  assert.equal(rows.find((r) => r.id === 'AUD-08').result, 'match');
  assert.match(rows.find((r) => r.id === 'AUD-08').detail, /Soldead1:1\/1, Soldead4:1\/1/);
  assert.equal(rows.find((r) => r.id === 'AUD-10').result, 'match');
  assert.match(rows.find((r) => r.id === 'AUD-10').detail, /rng match/);
  assert.equal(rows.find((r) => r.id === 'AUD-11').result, 'match');
  assert.equal(rows.find((r) => r.id === 'AUD-12').result, 'match');
  assert.match(rows.find((r) => r.id === 'AUD-15').detail, /ExBig\[-184\.\.-184\]x1.*Soldead1=-1500/);
  assert.ok(DEFAULT_SUITE.some((r) => r.run === 'snd-l4-combat-muted' && r.muted));
  assert.ok(DEFAULT_SUITE.some((r) => r.run === 'snd-l1-sp'));
  assert.ok(DEFAULT_SUITE.some((r) => r.run === 'snd-l3-soldead'));
});

test('diffSoundEvents ignores our step labelled `ticks` (the original ran frames 0..ticks-1)', () => {
  const orig = parseSoundBin(makeSoundBin([{ tick: 5, slot: 10, op: SOUND_OP.PLAY, flags: 0, caller: 0x41f49c }]));
  const ours = [{ tick: 5, type: 'snd_mg', arg: 1 }, { tick: 20, type: 'snd_pistol', arg: 0 }];
  assert.equal(diffSoundEvents(orig, ours, { ticks: 20 }).diffs.length, 0);
  assert.equal(diffSoundEvents(orig, ours, { ticks: 21 }).diffs.length, 1);
});

test('SPEC-DEBUG-114: voice-count columns for both sides, known loop diffs pass, and mutated ours voice count fails naming slot and tick', () => {
  const soundScript = path.join(path.dirname(fileURLToPath(import.meta.url)), 'sound.mjs');
  const origBuf = makeSoundBin([
    { tick: 6, slot: 10, op: SOUND_OP.PLAY, flags: 0, caller: 0x41f49c }, // MachineGun.wav (0x0a..0x13)
    { tick: 10, slot: 34, op: SOUND_OP.PLAY, flags: 0, caller: 0x420106 }, // Pistol.wav (0x22..0x23)
    { tick: 12, slot: 20, op: SOUND_OP.PLAY, flags: 1, volume: -2000, caller: 0x424c33 }, // Tank.wav loop (known diff)
  ]);
  const baseEvents = [
    { tick: 6, type: 'snd_mg', arg: 1 },
    { tick: 10, type: 'snd_pistol', arg: 0 },
  ];

  // Unit check of compareVoiceWindows & summarizeVoices for both sides
  const parsed = parseSoundBin(origBuf);
  const vSum = summarizeVoices(parsed.records, baseEvents, { ticks: 20 });
  assert.equal(vSum.observedTotal, 3);
  assert.equal(vSum.oursObservedTotal, 2);
  const vwOk = compareVoiceWindows(parsed.records, baseEvents, { ticks: 20 });
  assert.equal(vwOk.ok, true);
  assert.equal(vwOk.known.length, 1);
  assert.equal(vwOk.known[0].wav, 'Tank.wav');
  assert.equal(vwOk.unnamed.length, 0);

  const dir = mkdtempSync(path.join(tmpdir(), 'sound-114-'));
  try {
    const origPath = path.join(dir, 'sound.bin');
    const oursPath = path.join(dir, 'ours.json');
    const mutAddPath = path.join(dir, 'ours-add.json');
    const mutDropPath = path.join(dir, 'ours-drop.json');
    writeFileSync(origPath, origBuf);
    writeFileSync(oursPath, JSON.stringify({ events: baseEvents }));
    writeFileSync(mutAddPath, JSON.stringify({ events: [...baseEvents, { tick: 6, type: 'snd_mg', arg: 1 }] }));
    writeFileSync(mutDropPath, JSON.stringify({ events: [baseEvents[0]] }));

    const runCli = (uPath) => spawnSync(
      process.execPath,
      [soundScript, '--orig', origPath, '--ours', uPath, '--ticks', '20', '--run', 'test-114'],
      { encoding: 'utf8' },
    );

    // 1. Unmodified pair + known loop diff exits 0 and prints voice-count column headers for both sides
    const ok = runCli(oursPath);
    assert.equal(ok.status, 0, ok.stdout + ok.stderr);
    assert.match(ok.stdout, /\| Slot \| Sample \| Kind \| Cap \| Orig voices \| Ours voices \| Orig plays \| Ours plays \| Status \|/);
    assert.match(ok.stdout, /\| Run \| Tick \| Slot \| Sample \| Orig voices \| Ours voices \| Status \|/);
    assert.match(ok.stdout, /Tank\.wav.*known diff: ours loops via eng_loops/);
    assert.match(ok.stdout, /\| test-114 \| 6 \| 0x0a\.\.0x13 \| MachineGun\.wav \| 1 \| 1 \| match \|/);

    // 2a. Mutating ours voice count (+1 on MachineGun at tick 6) exits non-zero and names slot and tick
    const add = runCli(mutAddPath);
    assert.notEqual(add.status, 0);
    assert.match(add.stdout, /\| test-114 \| 6 \| 0x0a\.\.0x13 \| MachineGun\.wav \| 1 \| 2 \| DIFF \|/);
    assert.match(add.stderr, /tick 6 slot 0x0a\.\.0x13 \(MachineGun\.wav\): orig 1 vs ours 2/);

    // 2b. Mutating ours voice count (drop Pistol at tick 10) exits non-zero and names slot and tick
    const drop = runCli(mutDropPath);
    assert.notEqual(drop.status, 0);
    assert.match(drop.stdout, /\| test-114 \| 10 \| 0x22\.\.0x23 \| Pistol\.wav \| 1 \| 0 \| DIFF \|/);
    assert.match(drop.stderr, /tick 10 slot 0x22\.\.0x23 \(Pistol\.wav\): orig 1 vs ours 0/);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});

test('AUD-05: oursLoopVols and compareEngineLoops verify per-tick active state and dB volume', () => {
  assert.equal(LOOP_GROUPS.length, 7);

  // Nearest active member, Chebyshev max(|x|, |z|), ground state!=0 && state!=98, cutoff & shift
  const vols = oursLoopVols([
    { slot: 0x25, kind: 'tank', active: true, state: 98, pos: [100, 0, 100] },   // GU_WRECK ignored
    { slot: 0x26, kind: 'tank', active: true, state: 0, pos: [200, 0, 200] },    // state 0 ignored
    { slot: 0x27, kind: 'tank', active: true, state: 2, pos: [-1200, 0, 3000] }, // d = 3000 -> -3000
    { slot: 0x49, kind: 'apc2', active: true, state: 3, pos: [6501, 0, 100] },   // >= 6501 -> off
    { slot: 0x75, kind: 'jet', active: true, state: 3, pos: [20000, 0, -24000] }, // d = 24000 >> 3 = -3000
    { slot: 0x8e, kind: 'cobra', active: true, state: 3, pos: [400, 0, 17900] }, // 17900 >> 2 = -4475
    { slot: 0xd2, kind: 'c130', active: true, state: 3, pos: [0, 0, 30000] },    // 30000 >> 3 = -3750
  ]);
  assert.deepEqual(vols, [-3000, null, -3000, null, -4475, null, -3750]);
  assert.deepEqual(oursLoopVols([{ slot: 0x25, kind: 'tank', active: true, state: 2, pos: [100, 0, 100] }], { soundOn: false }), new Array(7).fill(null));

  const orig = parseSoundBin(makeSoundBin([
    { tick: 1, slot: 0x14, op: SOUND_OP.SETVOL, flags: 0, volume: -3000, caller: 0x424bfd },
    { tick: 1, slot: 0x14, op: SOUND_OP.PLAY, flags: 1, volume: -3000, caller: 0x424c33 },
    { tick: 2, slot: 0x14, op: SOUND_OP.SETVOL, flags: 0, volume: -2500, caller: 0x424bfd },
    { tick: 3, slot: 0x14, op: SOUND_OP.STOP, flags: 0, caller: 0x424be4 },
  ]));
  const traceMatch = [
    { tick: 1, entities: [{ slot: 0x25, kind: 'tank', active: true, state: 2, pos: [3000, 0, 100] }] },
    { tick: 2, entities: [{ slot: 0x25, kind: 'tank', active: true, state: 2, pos: [100, 0, 2500] }] },
    { tick: 3, entities: [{ slot: 0x25, kind: 'tank', active: true, state: 98, pos: [100, 0, 2000] }] }, // wrecked -> off
  ];
  const okLoop = compareEngineLoops(orig, traceMatch, { ticks: 5 });
  assert.equal(okLoop.ok, true);
  assert.equal(okLoop.matched, 2);
  assert.equal(okLoop.total, 2);
  const okRows = summarizeAudRows([{ name: 'loop-ok', level: 4, seed: 1, ticks: 5, origRecords: orig.records, oursEvents: [], oursTrace: traceMatch, diff: diffSoundEvents(orig, []), loopDiff: okLoop }]);
  const aud05Ok = okRows.find((r) => r.id === 'AUD-05');
  assert.equal(aud05Ok.result, 'match');
  assert.match(aud05Ok.detail, /2\/2 active loop ticks match \(Tank 2\/2\)/);

  // Muted run suppresses ours loops too
  const mutedOrig = parseSoundBin(makeSoundBin([{ tick: 1, slot: 0x14, op: SOUND_OP.STOP, flags: 0, caller: 0x4017a4 }]));
  assert.equal(compareEngineLoops(mutedOrig, traceMatch, { ticks: 5, muted: true }).total, 0);

  // Volume mismatch and active/inactive mismatch report DIFF
  const traceDiff = [
    { tick: 1, entities: [{ slot: 0x25, kind: 'tank', active: true, state: 2, pos: [2900, 0, 100] }] }, // -2900 != -3000
    { tick: 2, entities: [] }, // missing active loop
  ];
  const badLoop = compareEngineLoops(orig, traceDiff, { ticks: 5 });
  assert.equal(badLoop.ok, false);
  assert.equal(badLoop.matched, 0);
  assert.equal(badLoop.total, 2);
  const badRows = summarizeAudRows([{ name: 'loop-bad', level: 4, seed: 1, ticks: 5, origRecords: orig.records, oursEvents: [], oursTrace: traceDiff, diff: diffSoundEvents(orig, []), loopDiff: badLoop }]);
  const aud05Bad = badRows.find((r) => r.id === 'AUD-05');
  assert.equal(aud05Bad.result, 'DIFF');
  assert.match(aud05Bad.detail, /0\/2 active loop ticks match/);
  assert.match(formatSoundReport([{ name: 'loop-bad', level: 4, seed: 1, ticks: 5, origRecords: orig.records, oursEvents: [], diff: diffSoundEvents(orig, []), loopDiff: badLoop }], badRows), /## Engine loop diffs in `loop-bad`/);
});
