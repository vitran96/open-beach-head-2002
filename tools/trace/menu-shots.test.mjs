// node --test tools/trace/menu-shots.test.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import { MENU_STEPS, EXTRA_SETS, stepProblem, waitTarget } from '../wine-ref/menu-shots.mjs';

test('every MENU_STEPS and EXTRA_SETS step has a valid shape', () => {
  const all = [['MENU_STEPS', MENU_STEPS], ...Object.entries(EXTRA_SETS)];
  for (const [set, steps] of all) {
    assert.ok(steps.length > 0, `${set} is empty`);
    for (const st of steps) assert.equal(stepProblem(st), null, `${set}/${st.name}`);
  }
});

test('stepProblem accepts the new move action and waitFile option', () => {
  assert.equal(stepProblem({ name: 'm', waitMs: 1, action: ['move', 3, 4] }), null);
  assert.equal(stepProblem({ name: 'w', waitMs: 1, waitFile: ['BH2Game/BeachheadIn', 300] }), null);
});

test('stepProblem rejects malformed steps', () => {
  assert.match(stepProblem({ name: 'x', waitMs: 1, action: ['move', 3] }), /bad action/);
  assert.match(stepProblem({ name: 'x', waitMs: 1, action: ['drag', 3, 4] }), /bad action/);
  assert.match(stepProblem({ name: 'x', waitMs: 1, waitFile: ['BH2Game/BeachheadIn'] }), /waitFile/);
  assert.match(stepProblem({ name: 'x', waitFile: ['a', 3] }), /waitMs or atS/);
  assert.match(stepProblem({ name: 'x', waitMs: 1, shot: 'a.jpg' }), /shot/);
});

test('waitTarget maps waitFile and the legacy waitOut to a game-copy file', () => {
  assert.deepEqual(waitTarget({ waitFile: ['BH2Game/BeachheadIn', 300] }), ['BH2Game/BeachheadIn', 300]);
  assert.deepEqual(waitTarget({ waitOut: 300 }), ['BH2Game/BeachheadOut', 300]);
  assert.equal(waitTarget({ waitMs: 5 }), null);
});

test('new sets have the intended shape', () => {
  const scoreesc = EXTRA_SETS.scoreesc;
  assert.ok(scoreesc.some((s) => s.action && s.action[0] === 'key' && s.action[1] === 'Escape'));
  assert.ok(scoreesc.some((s) => s.waitFile && s.waitFile[0] === 'BH2Game/BeachheadIn'));
  assert.equal(EXTRA_SETS.titlehover.filter((s) => s.action && s.action[0] === 'move').length, 6);
  assert.equal(EXTRA_SETS.weapdata.filter((s) => /^c\d$/.test(s.name)).length, 9);
  assert.ok(EXTRA_SETS.weapprobe.some((s) => s.action && s.action[1] === 200 && s.action[2] === 58));
});

test('the won set clears level 1 before it leaves, and keeps both run files', () => {
  const s = EXTRA_SETS.won, at = (n) => s.findIndex((x) => x.name === n);
  assert.deepEqual(s[at('level1')].action, ['key', 'equal']);
  assert.ok(at('level1') < at('level2') && at('level2') < at('back'));
  assert.deepEqual([s[at('back')].cp[1], s[at('cont')].cp[1]], ['won-out', 'won-in']);
});
