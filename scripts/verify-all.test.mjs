// node --test scripts/verify-all.test.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { parseArgs, parseBaselines, parseCompareLine, compareLockstep, summarizeLevelsReport } from './verify-all.mjs';

test('lockstep-baselines.tsv parses cleanly with expected 135 rows', () => {
  const rows = parseBaselines(readFileSync(new URL('../spec/fidelity/lockstep-baselines.tsv', import.meta.url), 'utf8'));
  assert.equal(rows.length, 135);
});

test('parseCompareLine handles default, explicit kind, and no-hang lines', () => {
  assert.deepEqual(parseCompareLine('apc1 s1: 300/300'), {
    scenario: 'apc1', kind: 'default', seed: 1, matchedTicks: 300, totalTicks: 300, matchedLanded: 300,
  });
  assert.deepEqual(parseCompareLine('apc2 (soldier) s2: 1146/1500 t=1146: soldier#3 pos: orig (1,2,3)'), {
    scenario: 'apc2', kind: 'soldier', seed: 2, matchedTicks: 1146, totalTicks: 1500, matchedLanded: 1146,
  });
  assert.deepEqual(parseCompareLine('squad-long s1: 208/1500 t=208: hang; no-hang 669 t=669: pos'), {
    scenario: 'squad-long', kind: 'default', seed: 1, matchedTicks: 208, totalTicks: 1500, matchedLanded: 669,
  });
});

test('compareLockstep detects regressions, gains, and missing outputs', () => {
  const base = [
    { scenario: 'apc1', kind: 'default', seed: 1, matchedTicks: 300 },
    { scenario: 'squad-long', kind: 'no-hang', seed: 1, matchedTicks: 669 },
    { scenario: 'apc2', kind: 'soldier', seed: 2, matchedTicks: 1146 },
  ];
  const passOut = [
    parseCompareLine('apc1 s1: 300/300'),
    parseCompareLine('squad-long s1: 208/1500 t=208: hang; no-hang 800 t=800: pos'),
    parseCompareLine('apc2 (soldier) s2: 1146/1500 t=1146: pos'),
  ];
  const rPass = compareLockstep(base, passOut);
  assert.equal(rPass.ok, true);
  assert.equal(rPass.gains.length, 1);
  assert.equal(rPass.gains[0].actual, 800);

  const regOut = [
    parseCompareLine('apc1 s1: 299/300 t=299: rng'),
    parseCompareLine('squad-long s1: 208/1500 t=208: hang; no-hang 669'),
  ];
  const rReg = compareLockstep(base, regOut);
  assert.equal(rReg.ok, false);
  assert.equal(rReg.regressions.length, 2);
});

test('parseArgs handles --quick, --only, and rejects bad steps', () => {
  assert.deepEqual(parseArgs(['--quick']), { quick: true, only: null });
  assert.deepEqual(parseArgs(['--only', 'ctest']), { quick: false, only: ['ctest'] });
  assert.throws(() => parseArgs(['--only', 'bogus']), /unknown step/);
});

test('summarizeLevelsReport counts matching counts, spawns, and states', () => {
  const md = [
    '| Level | Seeds | Ticks | ENEMY (t1) | Spotlight | Counts (orig/ours) | Spawn ticks | Mapped state sequence |',
    '|---|---|---|---|---|---|---|---|',
    '| 1 | 1 | 3000 | 38 | false (match) | apc1 3/3; cobra 2/2 | match (apc1 100) | match |',
    '| 70 | 1 | 1029 | 256 | false (match) | tank 12/12; soldier 48/54 | DIFF: s1 soldier count 48/54 | s1: tank#0 |',
  ].join('\n');
  assert.deepEqual(summarizeLevelsReport(md), { total: 2, countsOk: 1, spawnsOk: 1, statesOk: 1 });
});
