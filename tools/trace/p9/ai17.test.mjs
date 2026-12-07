// node --test tools/trace/p9/ai17.test.mjs   (AI-17 grenade compare on a synthetic pair; end tick +1 must FAIL)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync, mkdirSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { oursGrenades, origGrenades, compare } from './ai17.mjs';
import { openExtra } from './lib.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'ai17.mjs');
const POOLS = (80 + 6 + 32 + 4 + 120) * 40;

// one grenade in slot 218 active on ticks 2..4, moving; one more born on tick 2 in slot 219 (index 2 at birth tick 2)
const ours = () => ({ trace: [0, 1, 2, 3, 4, 5].map((tick) => ({ tick, entities: [
  ...(tick >= 2 && tick <= 4 ? [{ slot: 218, kind: 'grenade', active: true, pos: [10, 5 + tick, -3] }] : []),
  ...(tick >= 2 && tick <= 3 ? [{ slot: 219, kind: 'grenade', active: true, pos: [-7, 1, 2] }] : []),
  { slot: 3, kind: 'tank', active: true, pos: [0, 0, 0] },
] })) });

// synthetic extra.bin. perTick[t] = [{ row, pos }] active grenade rows at tick t. version 1 = no grenade section.
function extraBuf(version, perTick) {
  const rs = 56 + POOLS + (version >= 2 ? 320 : 0);
  const buf = Buffer.alloc(8 + rs * perTick.length);
  buf.writeUInt32LE(0x58324842, 0); buf.writeUInt32LE(version, 4);   // "BH2X", version
  perTick.forEach((rows, t) => {
    const r = 8 + t * rs;
    buf.writeUInt32LE(t, r);                                           // tick
    buf.writeInt32LE(0, r + 28); buf.writeFloatLE(-1, r + 32);          // shield, enemy (checked by enemy.mjs)
    for (const { row, pos } of rows) {
      const o = r + 56 + POOLS + row * 40;
      buf.writeInt32LE(1, o);
      pos.forEach((c, k) => buf.writeFloatLE(c, o + 0x0C + 4 * k));
      buf.writeFloatLE(0.5, o + 0x18); buf.writeFloatLE(-1, o + 0x1C); buf.writeFloatLE(0, o + 0x20);
    }
  });
  return buf;
}
// the same grenades as ours(): row 2 on ticks 2..4 (moving), row 5 on ticks 2..3
const pair = (end = 4) => {
  const per = [0, 1, 2, 3, 4, 5].map((t) => [
    ...(t >= 2 && t <= end ? [{ row: 2, pos: [10, 5 + t, -3] }] : []),
    ...(t >= 2 && t <= 3 ? [{ row: 5, pos: [-7, 1, 2] }] : []),
  ]);
  return extraBuf(2, per);
};

function withDir(fn) {
  const dir = mkdtempSync(path.join(tmpdir(), 'ai17-'));
  try { return fn(dir); } finally { rmSync(dir, { recursive: true, force: true }); }
}
function readOrig(buf, dir) {
  const f = path.join(dir, 'extra.bin'); writeFileSync(f, buf);
  const X = openExtra(f);
  try { return origGrenades(X); } finally { X.close(); }
}

test('ours runs: birth, last active tick and last position per grenade', () => {
  const g = oursGrenades(ours());
  assert.deepEqual(g.map((x) => [x.slot, x.birth, x.end]), [[218, 2, 4], [219, 2, 3]]);
  assert.deepEqual(g[0].pos, [10, 9, -3]);
});

test('original v2 section runs: birth, end and last position per grenade row', () => withDir((dir) => {
  const o = readOrig(pair(), dir);
  assert.deepEqual(o.map((x) => [x.birth, x.end]), [[2, 4], [2, 3]]);
  assert.deepEqual(o[0].pos, [10, 9, -3]);
}));

test('synthetic original equal to ours passes (ai17 script exit 0)', () => withDir((dir) => {
  const u = oursGrenades(ours());
  const o = readOrig(pair(), dir);
  assert.ok(compare(o, u).every((r) => r.pass));
  const f = path.join(dir, 'ours.json');
  writeFileSync(f, JSON.stringify(ours()));
  writeFileSync(path.join(dir, 'extra.bin'), pair());
  const r = spawnSync(process.execPath, [script, '--ours', f], { encoding: 'utf8' });
  assert.equal(r.status, 0, r.stdout);
}));

test('mutation: original end tick +1 must FAIL', () => withDir((dir) => {
  const u = oursGrenades(ours());
  const o = readOrig(pair(5), dir);   // grenade row 2 stays active one tick longer
  const rows = compare(o, u);
  assert.equal(rows[0].pass, false);
  assert.equal(rows[1].pass, true);
}));

test('old-format extra.bin (v1, no grenade section) still parses; grenades null, ENEMY readable', () => withDir((dir) => {
  const f = path.join(dir, 'extra.bin');
  writeFileSync(f, extraBuf(1, [[], [], []]));
  const X = openExtra(f);
  try {
    assert.equal(X.n, 3);
    assert.equal(X.grenades(X.rec(0)), null);
    assert.equal(origGrenades(X), null);
    assert.equal(X.g(X.rec(1)).enemy, -1);
  } finally { X.close(); }
  const d = path.join(dir, 'ours'); mkdirSync(d);
  writeFileSync(path.join(d, 'ours.json'), JSON.stringify(ours()));
  writeFileSync(path.join(d, 'extra.bin'), extraBuf(1, [[], [], [], [], [], []]));
  const r = spawnSync(process.execPath, [script, '--ours', path.join(d, 'ours.json')], { encoding: 'utf8' });
  assert.equal(r.status, 1);
  assert.match(r.stdout, /not recorded/);
}));

test('script exits 1 while the original grenades are not recorded', () => withDir((dir) => {
  const f = path.join(dir, 'ours.json');
  writeFileSync(f, JSON.stringify(ours()));
  const r = spawnSync(process.execPath, [script, '--ours', f], { encoding: 'utf8' });
  assert.equal(r.status, 1);
  assert.match(r.stdout, /not recorded/);
}));
