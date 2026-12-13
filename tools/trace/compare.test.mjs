// node --test tools/trace/compare.test.mjs   (SPEC-DEBUG-106: tank_turret key on tank-shot s1, and the L32 s2 wreck row; no game run)
import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync, writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { open } from '../../tools/trace/p9/lib.mjs';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const compare = path.join(root, 'tools/trace/compare.mjs');
const oursFile = path.join(root, 'out/trace/lock-tank-shot-s1/ours.json');
const haveShot = existsSync(oursFile) && existsSync(path.join(root, 'out/trace/lock-tank-shot-s1/ticks.bin'));
const haveWreck = existsSync(path.join(root, 'out/trace/lvl-32-s2/ours.json'));

// Ours fixture: a turret entity (slot 0x31) active on ticks 1..last, as the original has it (active 1..293, gone at 294).
// Positions are the original's (SPEC-DEBUG-117); `grow` adds a 10 % error on z that grows with the displacement from the first detached sample.
const origTicks = path.join(root, 'out/trace/lock-tank-shot-s1/ticks.bin');
const withTurret = (last, grow = 0, bump = 0) => {
  const j = JSON.parse(readFileSync(oursFile, 'utf8')), T = open(origTicks);
  try {
    let z0 = null, bumped = false;
    j.trace.forEach((r, t) => {
      r.entities = r.entities.filter((e) => e.kind !== 'tank_turret');   // ours now reports its own turret: replace it, do not add a second
      if (t < 1 || t > last) return;
      const o = T.ent(T.tick(t), 0x31), det = o.parent === -1;
      let pos = [0, 0, 0];
      if (det) {
        z0 ??= o.z;
        pos = [o.x + (!bumped ? (bumped = true, bump) : 0), o.y, o.z + grow * 0.1 * (o.z - z0)];
      }
      r.entities.push({ slot: 0x31, kind: 'tank_turret', active: true, state: 0, pos });
    });
  } finally { T.close(); }
  return j;
};
const runShot = (ours) => spawnSync(process.execPath, [compare], { cwd: root, encoding: 'utf8', env: { ...process.env, SCENARIO: 'tank-shot', SEEDS: '1', OURS_JSON: ours } });

test('tank_turret: ours turret gone at t294 = orig, PASS', { skip: !haveShot && 'needs out/trace/lock-tank-shot-s1' }, () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'turret-'));
  try {
    const f = path.join(dir, 'ours.json');
    writeFileSync(f, JSON.stringify(withTurret(293)));
    const r = runShot(f);
    assert.match(r.stdout, /tank-shot s1 tank_turret: PASS 450\/450 ticks/, r.stdout + r.stderr);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});

test('tank_turret: turret removal moved by 1 (gone at t295) FAILs at t=294', { skip: !haveShot && 'needs out/trace/lock-tank-shot-s1' }, () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'turret-'));
  try {
    const f = path.join(dir, 'ours.json');
    writeFileSync(f, JSON.stringify(withTurret(294)));
    const r = runShot(f);
    assert.notEqual(r.status, 0);
    assert.match(r.stdout, /tank-shot s1 tank_turret: FAIL t=294: tank_turret active slots: orig \[\], ours \[0x31\]/, r.stdout);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});

test('tank_turret position: a 10 % growing z error FAILs and names the axis and tick', { skip: !haveShot && 'needs out/trace/lock-tank-shot-s1' }, () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'turret-'));
  try {
    const f = path.join(dir, 'ours.json');
    writeFileSync(f, JSON.stringify(withTurret(293, 1)));
    const r = runShot(f);
    assert.notEqual(r.status, 0);
    assert.match(r.stdout, /tank-shot s1 tank_turret: FAIL t=\d+: tank_turret 0x31 z: /, r.stdout);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});

test('tank_turret position: a 0.5 unit offset still PASSes', { skip: !haveShot && 'needs out/trace/lock-tank-shot-s1' }, () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'turret-'));
  try {
    const f = path.join(dir, 'ours.json');
    writeFileSync(f, JSON.stringify(withTurret(293, 0, 0.5)));
    const r = runShot(f);
    assert.match(r.stdout, /tank-shot s1 tank_turret: PASS 450\/450 ticks/, r.stdout + r.stderr);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});

test('wreck: L32 s2 wreck stops the shell at t1638 in both', { skip: !haveWreck && 'needs out/trace/lvl-32-s2' }, () => {
  const r = spawnSync(process.execPath, [compare], { cwd: root, encoding: 'utf8', env: { ...process.env, WRECK: '1', SCENARIO: '' } });
  assert.match(r.stdout, /wreck L32 s2 t1638: ours 1638, orig 1638, PASS/, r.stdout + r.stderr);
});
