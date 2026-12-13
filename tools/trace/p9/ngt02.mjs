// SPEC-DEBUG-107 night check (level 24): the spotlight switches off on the first tick where shield < 26, and at no other tick, on both sides.
// node tools/trace/p9/ngt02.mjs [--root out/trace]   reads <root>/lvl-24-s<n>/ours.json (per-tick spotlight, shield) and out/trace/lvl-24-s<n>/ticks.bin + extra.bin (orig). Exit 1 on any mismatch.
import fs from 'node:fs';
import { helpOnly } from '../../../scripts/lib.mjs';
helpOnly(import.meta.url);
import { open, openExtra } from './lib.mjs';
const argv = process.argv.slice(2), root = argv.includes('--root') ? argv[argv.indexOf('--root') + 1] : 'out/trace';
const LOW = 26, SEEDS = [1, 2, 3];

// on[i]: spotlight on at tick i; shield[i]: shield at tick i. Facts are taken over ticks >= 1 (t0 is the pre-step snapshot).
function facts(on, shield) {
  const transitions = [];
  for (let i = 1; i < on.length; i++) if (on[i] !== on[i - 1]) transitions.push(i);
  const offs = transitions.filter((i) => on[i - 1] && !on[i]);
  let firstLow = -1;
  for (let i = 1; i < shield.length && firstLow < 0; i++) if (shield[i] < LOW) firstLow = i;
  const pass = on[1] === true && transitions.length === 1 && offs.length === 1 && offs[0] === firstLow;
  return { switchOff: offs[0] ?? -1, firstLow, transitions, pass };
}

function origSide(seed) {
  const d = `out/trace/lvl-24-s${seed}`, T = open(`${d}/ticks.bin`), X = openExtra(`${d}/extra.bin`);
  const on = [], shield = [];
  for (let i = 0; i < T.n; i++) { on.push(T.ent(T.tick(i), 1).active === 1); shield.push(X.g(X.rec(i)).shield); }
  T.close(); X.close();
  return facts(on, shield);
}

let failed = false;
for (const seed of SEEDS) {
  const j = JSON.parse(fs.readFileSync(`${root}/lvl-24-s${seed}/ours.json`, 'utf8'));
  const missing = j.trace.filter((r) => typeof r.spotlight !== 'boolean').length;
  const ours = facts(j.trace.map((r) => r.spotlight), j.trace.map((r) => r.shield));
  const orig = origSide(seed);
  const equal = orig.switchOff === ours.switchOff && orig.switchOff >= 0;
  const ok = equal && orig.pass && ours.pass && missing === 0;
  failed ||= !ok;
  console.log(`s${seed}: spotlight missing on ${missing} ticks; switch-off orig t${orig.switchOff} ours t${ours.switchOff} ${equal ? 'EQUAL' : 'DIFF'}; first shield<26 orig t${orig.firstLow} ours t${ours.firstLow}; never-otherwise orig ${orig.pass ? 'PASS' : 'FAIL'} ours ${ours.pass ? 'PASS' : 'FAIL'}; ${ok ? 'PASS' : 'FAIL'}`);
}
process.exitCode = failed ? 1 : 0;
