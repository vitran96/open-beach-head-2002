// Audio recording of the final mix (SPEC-DEBUG-090/091).
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { startGame, stopGame } from './lib/game.mjs';

let g;
beforeEach(async (t) => { g = await startGame({ level: 1, seed: 42 }, t); });
afterEach((t) => stopGame(g, t));
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

it('records a valid 16-bit stereo WAV with sound in it and refuses paths outside out/', async () => {
  for (const p of ['/tmp/x.wav', 'out/../x.wav', 'out/x.png', 'x.wav']) assert.equal((await g.call('audio_record_start', { path: p }).catch((e) => e)).message?.includes('path must be'), true, p);
  await assert.rejects(g.call('audio_record_stop'), /not recording/);
  const path = `${g.dir}/rec.wav`;
  await g.call('audio_record_start', { path });
  await g.call('input', { game: { fire: true }, ticks: 60 });
  await g.step(100); await sleep(1000);               // audio runs on the device clock, give it time to play
  const r = await g.call('audio_record_stop');
  assert.ok(r.frames > 20000 && [44100, 48000].includes(r.rate), JSON.stringify(r));
  const b = fs.readFileSync(path);
  assert.equal(b.toString('latin1', 0, 4), 'RIFF'); assert.equal(b.toString('latin1', 8, 16), 'WAVEfmt ');
  assert.equal(b.readUInt16LE(22), 2); assert.equal(b.readUInt16LE(34), 16);
  assert.equal(b.readUInt32LE(40), r.frames * 4); assert.equal(b.length, 44 + r.frames * 4);
  let peak = 0; for (let i = 44; i + 1 < b.length; i += 2) peak = Math.max(peak, Math.abs(b.readInt16LE(i)));
  assert.ok(peak > 100, `silent recording, peak ${peak}`);
});
