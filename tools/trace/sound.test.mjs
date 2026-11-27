import test from 'node:test';
import assert from 'node:assert/strict';
import {
  SOUND_MAGIC, SOUND_VERSION, SOUND_RECORD_SIZE, SOUND_OP, SOUND_SLOTS,
  slotInfo, origEventOf, oursWavOf, parseSoundBin, diffSoundEvents,
  summarizeAudRows, formatSoundReport, parseArgs,
} from './sound.mjs';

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
  assert.deepEqual(p, { batch: false, level: 24, seed: 3, ticks: 300, input: undefined, run: 'r1', orig: undefined, out: undefined });
  assert.equal(parseArgs(['--out', 'spec/analysis/trace-sound.md']).batch, true);
  assert.throws(() => parseArgs(['--level', '0']), /invalid level/);
});
