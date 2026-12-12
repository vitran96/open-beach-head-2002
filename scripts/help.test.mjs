// Every script that starts a build, a game or Wine answers --help without side effects (helpOnly in scripts/lib.mjs).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';

for (const s of ['scripts/build.mjs', 'scripts/package.mjs', 'tools/trace/report.mjs', 'tools/trace/compare.mjs']) {
  test(`${s} --help prints usage and exits`, () => {
    const r = spawnSync(process.execPath, [s, '--help'], { encoding: 'utf8', timeout: 10000 });
    assert.equal(r.status, 0, r.stderr);
    assert.ok(r.stdout.length > 40 && !r.stdout.includes('//'), r.stdout);
    assert.ok(!/ninja|Configuring|wine/i.test(r.stdout.split('\n')[0]));
  });
}
