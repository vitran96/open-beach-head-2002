// node --test tools/trace/ngt02.test.mjs   (SPEC-DEBUG-107: ours per-tick spotlight on level 24, and the NGT-02 switch-off check)
import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync, writeFileSync, mkdirSync, mkdtempSync, rmSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const script = path.join(root, 'tools/trace/p9/ngt02.mjs');
const seeds = [1, 2, 3];
const oursOf = (dir, s) => path.join(dir, `lvl-24-s${s}`, 'ours.json');
const haveData = seeds.every((s) => existsSync(oursOf(path.join(root, 'out/trace'), s)) && existsSync(path.join(root, `out/trace/lvl-24-s${s}/extra.bin`)));
const skip = !haveData && 'needs out/trace/lvl-24-s{1,2,3} (tools/trace/ours.mjs recording + orig ticks/extra)';

test('SPEC-DEBUG-107 ours trace of level 24 has a spotlight value on every tick', { skip }, () => {
  for (const s of seeds) {
    const j = JSON.parse(readFileSync(oursOf(path.join(root, 'out/trace'), s), 'utf8'));
    const missing = j.trace.filter((r) => typeof r.spotlight !== 'boolean').length;
    assert.equal(missing, 0, `seed ${s}: ${missing} tick records without spotlight`);
  }
});

test('SPEC-DEBUG-107 ngt02 passes: equal switch-off ticks, spotlight off only at first shield<26 tick', { skip }, () => {
  const r = spawnSync(process.execPath, [script], { cwd: root, encoding: 'utf8' });
  assert.equal(r.status, 0, r.stdout + r.stderr);
  assert.equal((r.stdout.match(/EQUAL/g) ?? []).length, 3, r.stdout);
});

test('SPEC-DEBUG-107 ngt02 fails when the ours switch-off tick moves by 1', { skip }, () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'ngt02-'));
  try {
    for (const s of seeds) {
      mkdirSync(path.join(dir, `lvl-24-s${s}`));
      const j = JSON.parse(readFileSync(oursOf(path.join(root, 'out/trace'), s), 'utf8'));
      if (s === 1) {
        const t = j.trace.findIndex((r) => r.spotlight === false);   // ours switch-off tick
        j.trace[t].spotlight = true;   // move the switch-off one tick later
        j.trace[t + 1].spotlight = false;
      }
      writeFileSync(oursOf(dir, s), JSON.stringify(j));
    }
    const r = spawnSync(process.execPath, [script, '--root', dir], { cwd: root, encoding: 'utf8' });
    assert.notEqual(r.status, 0, 'moved switch-off must fail');
    assert.match(r.stdout, /s1: .*DIFF/);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
