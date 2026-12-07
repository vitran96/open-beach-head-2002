// node --test tools/trace/enemy.test.mjs   (SPEC-DEBUG-108: ENEMY compared on every tick)
import test from 'node:test';
import assert from 'node:assert/strict';
import { writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { diffEnemy } from './enemy.mjs';

const RS = 56 + (80 + 6 + 32 + 4 + 120) * 40;   // extra.bin record size (p9/lib.mjs openExtra)
const TICKS = 5;
// synthetic extra.bin: 8-byte header, then one record per tick with ENEMY as float32 at record offset 32
function makeExtra(dir, enemy) {
  const buf = Buffer.alloc(8 + TICKS * RS);
  enemy.forEach((v, t) => buf.writeFloatLE(v, 8 + t * RS + 32));
  const f = path.join(dir, 'extra.bin');
  writeFileSync(f, buf);
  return f;
}
const oursOf = (enemy) => enemy.map((v, tick) => ({ tick, enemy: v }));

test('SPEC-DEBUG-108 ENEMY equal on every tick passes', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'enemy-'));
  try {
    const enemy = [6, 6, 6, 5, 5];
    const r = diffEnemy(makeExtra(dir, enemy), oursOf(enemy));
    assert.equal(r.firstDiv, null);
    assert.equal(r.n, TICKS);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});

test('SPEC-DEBUG-108 ENEMY off by one at one tick fails and names the tick', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'enemy-'));
  try {
    const enemy = [6, 6, 6, 5, 5];
    const ours = oursOf(enemy);
    ours[3].enemy = 6;   // mutated copy: one soldier counted on the wrong tick
    const r = diffEnemy(makeExtra(dir, enemy), ours);
    assert.equal(r.firstDiv?.tick, 3);
    assert.match(r.firstDiv.reason, /orig 5, ours 6/);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
