// node --test scripts/fidelity-score.test.mjs   (SPEC-FID-002..004)
import test from 'node:test';
import assert from 'node:assert/strict';
import { parse, score } from './fidelity-score.mjs';

const T = (rows) => rows.map((r) => r.join('\t')).join('\n');

test('area weight is split over its items; partial, fraction and unchecked credit', () => {
  const card = parse(T([['#weight', 'ai', '3'], ['#weight', 'audio', '1'],
    ['a1', 'ai', 'x', 'match', 'trace'], ['a2', 'ai', 'y', '0.5', 'lockstep 750/1500'], ['a3', 'ai', 'z', 'unchecked'],
    ['s1', 'audio', 'w', 'partial', 'spec']]));
  assert.deepEqual(card.errors, []);
  const r = score(card);
  assert.equal(r.areas[0].score, 0.5);          // (1 + 0.5 + 0) / 3
  assert.equal(r.areas[1].score, 0.5);
  assert.equal(r.total, 0.5);
  assert.equal(r.areas[0].checked, 2);
  assert.equal(r.pass, false);
});

test('gate needs 90% total and 75% in every area', () => {
  const one = (aud) => score(parse(T([['#weight', 'ai', '9'], ['#weight', 'audio', '1'],
    ['a1', 'ai', 'x', 'match', 'e'], ['s1', 'audio', 'w', aud, 'e']])));
  assert.equal(one('match').pass, true);
  assert.equal(one('0.75').pass, true);
  assert.equal(one('0.7').total >= 0.9, true);   // 90% total but audio below 75%
  assert.equal(one('0.7').pass, false);
});

test('format errors: credit without evidence, bad status, duplicate id, area without weight', () => {
  const { errors } = parse(T([['#weight', 'ai', '1'],
    ['a1', 'ai', 'x', 'match'], ['a2', 'ai', 'y', 'mostly', 'e'], ['a2', 'ai', 'z', 'differ', 'e'], ['b1', 'ui', 'q', 'unchecked']]));
  assert.equal(errors.length, 4);
  assert.match(errors.join('\n'), /needs evidence[\s\S]*not match[\s\S]*duplicate[\s\S]*no #weight/);
});

test('accepted rows are left out of the area, differ rows still count as 0', () => {
  const r = (st) => score(parse(T([['#weight', 'ui', '1'], ['u1', 'ui', 'a', 'match', 'e'], ['u2', 'ui', 'b', st, 'e']]))).areas[0].score;
  assert.equal(r('differ'), 0.5);
  assert.equal(r('accepted'), 1);
});

test('a match row whose evidence says ACCEPTED is a format error', () => {
  const { errors } = parse(T([['#weight', 'ui', '1'], ['u1', 'ui', 'a', 'match', 'equal; difference ACCEPTED by the maintainer']]));
  assert.match(errors.join('\n'), /cannot carry an accepted difference/);
});
