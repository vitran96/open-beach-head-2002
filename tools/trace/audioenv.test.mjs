import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { readWav, envelope } from './audioenv.mjs';

function sine(file, amp, secs = 1, rate = 44100) {
  const n = rate * secs, d = Buffer.alloc(n * 4);
  for (let i = 0; i < n; i++) { const v = Math.round(amp * 32767 * Math.sin(2 * Math.PI * 440 * i / rate)); d.writeInt16LE(v, i * 4); d.writeInt16LE(v, i * 4 + 2); }
  const h = Buffer.alloc(44); h.write('RIFF', 0); h.writeUInt32LE(36 + d.length, 4); h.write('WAVEfmt ', 8); h.writeUInt32LE(16, 16); h.writeUInt16LE(1, 20); h.writeUInt16LE(2, 22);
  h.writeUInt32LE(rate, 24); h.writeUInt32LE(rate * 4, 28); h.writeUInt16LE(4, 32); h.writeUInt16LE(16, 34); h.write('data', 36); h.writeUInt32LE(d.length, 40);
  fs.writeFileSync(file, Buffer.concat([h, d]));
}
test('a half-scale sine is -9.0 dB RMS and -6.0 dB peak, 10 windows per second; half the amplitude is 6 dB lower', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'audioenv-')), a = path.join(dir, 'a.wav'), b = path.join(dir, 'b.wav');
  sine(a, 0.5); sine(b, 0.25);
  const ea = envelope(readWav(a)), eb = envelope(readWav(b));
  assert.equal(ea.win.length, 10);
  assert.ok(Math.abs(ea.rms - -9.03) < 0.05 && Math.abs(ea.peak - -6.02) < 0.05, JSON.stringify(ea));
  assert.ok(Math.abs(eb.rms - ea.rms + 6.02) < 0.05);
  fs.rmSync(dir, { recursive: true });
});
