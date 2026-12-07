#!/usr/bin/env node
// RUL-09: CH53 ENEMY weight. Compares ENEMY (the threat counter) orig vs ours.
// node tools/trace/p9/rul09.mjs                         no arguments: prints the ch53 / ch53-long ENEMY change list (unchanged report)
// node tools/trace/p9/rul09.mjs --scenario <name> [--seed <n>] [--orig <extra.bin>] [--ours <ours.json>]
//   dirs default to out/trace/lock-<scenario>-s<seed>/ (seed default 1). Items, each PASS/FAIL:
//   (1) ENEMY equal on every tick (tools/trace/enemy.mjs diffEnemy)
//   (2) a CH53 killed in flight: ENEMY -6 on the same tick in both (-6 only comes from game.c CH53 with i[0] == 0)
//   (3) a released soldier killed: ENEMY -1 on the same tick in both (any -1 change; soldier identity is not in the trace)
// Exit 0 when all items pass, 1 on any mismatch or missing data (missing = FAIL), 2 on usage error. --help prints this.
import fs from 'node:fs';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { open, openExtra, slotsOfKind } from './lib.mjs';
import { diffEnemy } from '../enemy.mjs';

const D = 'out/trace';

// ENEMY change events of one side: { tick, from, to, delta } for every tick where the value moved.
export function enemyEvents(values) {
  const ev = [];
  for (let t = 1; t < values.length; t++) if (values[t] !== values[t - 1]) ev.push({ tick: t, from: values[t - 1], to: values[t], delta: values[t] - values[t - 1] });
  return ev;
}

const ticksWithDelta = (ev, d) => ev.filter((e) => e.delta === d).map((e) => e.tick);

// Items 2 and 3: the same ticks carry the same delta on both sides. No such event on either side = FAIL (nothing verified).
function deltaItem(id, label, d, evO, evS) {
  const o = ticksWithDelta(evO, d), s = ticksWithDelta(evS, d);
  if (o.length === 0 && s.length === 0) return { id, pass: false, text: `${label}: no ENEMY ${d} event on either side, nothing to verify` };
  const same = o.length === s.length && o.every((t, i) => t === s[i]);
  if (same) return { id, pass: true, text: `${label}: ENEMY ${d} on ticks [${o.join(', ')}] in both` };
  const at = Math.max(0, o.findIndex((t, k) => t !== s[k]));
  return { id, pass: false, text: `${label}: ENEMY ${d} orig ticks [${o.join(', ')}], ours [${s.join(', ')}]; first difference at tick ${o[at] ?? '-'} (orig) / ${s[at] ?? '-'} (ours)` };
}

// origEnemy / oursEnemy: ENEMY per tick arrays. firstDiv: result of diffEnemy for item 1 (null when equal).
export function judge({ origEnemy, oursEnemy, firstDiv }) {
  const evO = enemyEvents(origEnemy), evS = enemyEvents(oursEnemy);
  const items = [];
  if (firstDiv === null && origEnemy.length > 0) items.push({ id: 1, pass: true, text: `ENEMY equal on every tick (${origEnemy.length} ticks)` });
  else items.push({ id: 1, pass: false, text: `ENEMY differs or data missing: ${firstDiv ? `tick ${firstDiv.tick}, ${firstDiv.reason}` : 'no ticks'}` });
  items.push(deltaItem(2, 'CH53 killed in flight (-6)', -6, evO, evS));
  items.push(deltaItem(3, 'released soldier killed (-1)', -1, evO, evS));
  return { items, pass: items.every((i) => i.pass), evO, evS };
}

const fmt = (evs) => (evs.length ? evs.map((e) => `t${e.tick} ${e.from}->${e.to} (${e.delta > 0 ? '+' : ''}${e.delta})`).join(', ') : '(none)');
const allMissing = (text) => ({ items: [1, 2, 3].map((id) => ({ id, pass: false, text })), pass: false, evO: [], evS: [] });

// Reads both sides from explicit files. Missing files or a rng-only ours.json => FAIL items, not an exception.
export function runRul09({ origFile, oursFile }) {
  const missing = [origFile, oursFile].filter((f) => !fs.existsSync(f));
  if (missing.length) return allMissing(`missing data: ${missing.join(', ')}`);
  const ours = JSON.parse(fs.readFileSync(oursFile, 'utf8'));
  if (!Array.isArray(ours.trace)) return allMissing(`missing data: ${oursFile} has no trace[] (rng-only file)`);
  const X = openExtra(origFile);
  const origEnemy = Array.from({ length: X.n }, (_, i) => X.g(X.rec(i)).enemy);
  X.close();
  const firstDiv = diffEnemy(origFile, ours.trace).firstDiv;
  return judge({ origEnemy, oursEnemy: ours.trace.map((x) => x.enemy), firstDiv });
}

// The original no-argument report: ENEMY changes and soldiers ever active per ch53 scenario seed.
function legacyReport() {
  for (const sc of ['ch53', 'ch53-long']) for (const s of [1, 2, 3, 4, 5]) {
    const X = openExtra(`${D}/lock-${sc}-s${s}/extra.bin`), T = open(`${D}/lock-${sc}-s${s}/ticks.bin`); const ev = []; let prev = null;
    for (let i = 0; i < Math.min(X.n, T.n); i++) { const g = X.g(X.rec(i)); if (g.enemy !== prev) { if (prev !== null) ev.push(`t${i}:${prev}->${g.enemy}`); prev = g.enemy; } }
    // soldiers released: count infantry slots that became active
    const seen = new Set(); for (let i = 0; i < T.n; i++) { const r = T.tick(i); for (const sl of slotsOfKind('infantry')) if (T.ent(r, sl).active === 1) seen.add(sl); }
    console.log(`${sc} s${s}: ENEMY start ${X.g(X.rec(1)).enemy}, changes ${ev.length}: ${ev.join(' ')} | soldiers ever active ${seen.size}`);
    X.close(); T.close();
  }
}

const USAGE = 'usage: node tools/trace/p9/rul09.mjs [--scenario <name> [--seed <n>]] [--orig <extra.bin>] [--ours <ours.json>]   (--help for details)';

function main(argv) {
  if (argv.length === 0) { legacyReport(); return 0; }
  if (argv.includes('--help')) {
    console.log(fs.readFileSync(fileURLToPath(import.meta.url), 'utf8').split('\n').filter((l) => l.startsWith('//')).map((l) => l.replace(/^\/\/ ?/, '')).join('\n'));
    return 0;
  }
  const opt = {};
  for (let i = 0; i < argv.length; i += 2) {
    const k = argv[i], v = argv[i + 1];
    if (!['--scenario', '--seed', '--orig', '--ours'].includes(k) || v === undefined || v.startsWith('--')) { console.error(USAGE); return 2; }
    opt[k.slice(2)] = v;
  }
  const seed = opt.seed ?? '1';
  if (!/^\d+$/.test(seed) || (!opt.scenario && !(opt.orig && opt.ours))) { console.error(USAGE); return 2; }
  const dir = opt.scenario ? `${D}/lock-${opt.scenario}-s${seed}` : null;
  const origFile = opt.orig ?? `${dir}/extra.bin`, oursFile = opt.ours ?? `${dir}/ours.json`;
  const r = runRul09({ origFile, oursFile });
  console.log(`RUL-09 ${opt.scenario ?? 'custom'} seed ${seed}: orig ${origFile}, ours ${oursFile}`);
  console.log(`ENEMY changes orig: ${fmt(r.evO)}`);
  console.log(`ENEMY changes ours: ${fmt(r.evS)}`);
  for (const it of r.items) console.log(`item ${it.id} ${it.pass ? 'PASS' : 'FAIL'}: ${it.text}`);
  return r.pass ? 0 : 1;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) process.exitCode = main(process.argv.slice(2));
