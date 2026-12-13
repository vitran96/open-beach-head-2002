// node --test tools/trace/aimtune.test.mjs   (L101: stageLevel unlinks symlinks before writing and drops stale Level_* stubs)
import test from 'node:test';
import assert from 'node:assert/strict';
import { lstatSync, mkdirSync, mkdtempSync, readFileSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { stageLevel } from './p9/aimtune.mjs';

test('L101: aimtune stageLevel unlinks symlink before writing so target is untouched', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'aimtune-l101-'));
  try {
    const shipped = path.join(dir, 'shipped'), scen = path.join(dir, 'scenarios');
    mkdirSync(shipped); mkdirSync(scen);
    const target77 = path.join(shipped, 'Level_77'), target78 = path.join(shipped, 'Level_78');
    writeFileSync(target77, 'SHIPPED_77');
    writeFileSync(target78, 'SHIPPED_78');
    symlinkSync(target77, path.join(scen, 'Level_77'));
    symlinkSync(target78, path.join(scen, 'Level_78'));
    writeFileSync(path.join(scen, 'Level_82'), 'STALE_STUB');

    stageLevel(scen, 77, 'SCENARIO_77');

    assert.equal(readFileSync(target77, 'utf8'), 'SHIPPED_77');
    assert.equal(readFileSync(path.join(scen, 'Level_77'), 'utf8'), 'SCENARIO_77');
    assert.equal(lstatSync(path.join(scen, 'Level_77')).isSymbolicLink(), false);
    assert.equal(lstatSync(path.join(scen, 'Level_78')).isSymbolicLink(), true);
    assert.equal(lstatSync(path.join(scen, 'Level_82'), { throwIfNoEntry: false }), undefined);
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
