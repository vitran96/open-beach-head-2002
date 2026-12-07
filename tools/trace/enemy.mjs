// ENEMY per tick, original (extra.bin float at +32 of each record) vs ours (state.enemy in the ours trace). SPEC-DEBUG-108.
import { openExtra } from './p9/lib.mjs';
export function diffEnemy(extraFile, oursTrace) {
  const X = openExtra(extraFile);
  try {
    if (X.n !== oursTrace.length) return { n: Math.min(X.n, oursTrace.length), firstDiv: { tick: Math.min(X.n, oursTrace.length), reason: `record count: orig ${X.n}, ours ${oursTrace.length}` } };
    for (let t = 0; t < X.n; t++) {
      const orig = X.g(X.rec(t)).enemy, ours = oursTrace[t].enemy;
      if (orig !== ours) return { n: X.n, firstDiv: { tick: t, reason: `ENEMY orig ${orig}, ours ${ours}` } };
    }
    return { n: X.n, firstDiv: null };
  } finally { X.close(); }
}
