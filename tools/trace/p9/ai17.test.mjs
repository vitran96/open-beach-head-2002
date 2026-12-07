// node --test tools/trace/p9/ai17.test.mjs   (AI-17 grenade compare on a synthetic pair; end tick +1 must FAIL)
import test from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { oursGrenades, compare } from './ai17.mjs';

const script = path.join(path.dirname(fileURLToPath(import.meta.url)), 'ai17.mjs');

// one grenade in slot 218 active on ticks 2..4, moving; one more born on tick 2 in slot 219 (index 2 at birth tick 2)
const ours = () => ({ trace: [0, 1, 2, 3, 4, 5].map((tick) => ({ tick, entities: [
  ...(tick >= 2 && tick <= 4 ? [{ slot: 218, kind: 'grenade', active: true, pos: [10, 5 + tick, -3] }] : []),
  ...(tick >= 2 && tick <= 3 ? [{ slot: 219, kind: 'grenade', active: true, pos: [-7, 1, 2] }] : []),
  { slot: 3, kind: 'tank', active: true, pos: [0, 0, 0] },
] })) });

test('ours runs: birth, last active tick and last position per grenade', () => {
  const g = oursGrenades(ours());
  assert.deepEqual(g.map((x) => [x.slot, x.birth, x.end]), [[218, 2, 4], [219, 2, 3]]);
  assert.deepEqual(g[0].pos, [10, 9, -3]);
});

test('synthetic original equal to ours passes', () => {
  const u = oursGrenades(ours());
  const o = structuredClone(u).map((g) => ({ ...g, pos: [g.pos[0] + 0.5, g.pos[1], g.pos[2]] }));
  assert.ok(compare(o, u).every((r) => r.pass));
});

test('mutation: original end tick +1 must FAIL', () => {
  const u = oursGrenades(ours());
  const o = structuredClone(u);
  o[0].end += 1;
  const rows = compare(o, u);
  assert.equal(rows[0].pass, false);
  assert.equal(rows[1].pass, true);
});

test('script exits 1 while the original grenades are not recorded', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'ai17-'));
  try {
    const f = path.join(dir, 'ours.json');
    writeFileSync(f, JSON.stringify(ours()));
    const r = spawnSync(process.execPath, [script, '--ours', f], { encoding: 'utf8' });
    assert.equal(r.status, 1);
    assert.match(r.stdout, /not recorded/);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
