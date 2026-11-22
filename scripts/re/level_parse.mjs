#!/usr/bin/env node
// Parse BH2Game/Level_NN exactly like BH2.exe's loader (spec/re/fmt-level.md).
// Usage: node scripts/re/level_parse.mjs [BH2Game dir] [out.tsv]   (defaults out/assets/BH2Game, out/re/P1-10/levels.tsv)
// Exits non-zero on any unexplained token. The engine reads whitespace-separated tokens; a token matching no
// keyword is silently skipped, which is how '//' comments work. We emulate that, then audit what was skipped.
import { mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import path from 'node:path';

// slot ranges (first, count) per object kind, from the loader
const KINDS = { TANK: [0x25, 12], APC1: [0x49, 4], APC2: [0x4d, 4], APC3: [0x51, 4],
  JET: [0x75, 16], BOMBER: [0x85, 9], COBRA: [0x8e, 12], CH53: [0xb2, 8], C130: [0xd2, 8] };
// direction-group ranges (lo, hi inclusive): APC1/2/3 share one group
const GROUPS = [['TANK', 0x25, 0x30], ['APC', 0x49, 0x54], ['JET', 0x75, 0x84], ['BOMBER', 0x85, 0x8d],
  ['COBRA', 0x8e, 0x99], ['CH53', 0xb2, 0xb9], ['C130', 0xd2, 0xd9]];
const DIRS = { North: 1, South: 2, East: 3, West: 4 };
const C130_INTS = new Set(['passes', 'troops1', 'troops2', 'hdrop', 'adrop', 'pdrop', 'mdrop']);
const C130_CAP = { troops1: 16, troops2: 16, hdrop: 4, adrop: 4, pdrop: 4, mdrop: 4 };
// tokens the engine ignores although they look intentional (typos / unknown names in data)
const IGNORED_OK = new Set(['Nightime', 'Far', 'pasess', 'troops', 'troops3', 'troops4', 'troops5']);
const INT = /^[+-]?\d+$/;

function parse(file) {
  const buf = readFileSync(file);
  if (buf.some((b) => b > 127)) throw new Error(`${file}: non-ascii`); // ascii-only is part of the format
  const text = buf.toString('latin1');
  if (!text.includes('\r\n') || text.replaceAll('\r\n', '').includes('\n')) throw new Error('expected CRLF');
  const toks = []; // [token, is_comment_line]
  for (const line of text.split('\r\n')) {
    const ws = line.split(/[ \t\n\r\x0b\x0c\x1c-\x1f]+/).filter(Boolean);
    const c = ws.length > 0 && (ws[0].startsWith('//') || ws[0].startsWith('/*'));
    for (const t of ws) toks.push([t, c]);
  }
  const L = { ammo: null, aggr: null, daytime: 0, spotlight: 0, crosshair: 0, bombers: 0, altgun: 0, units: {}, dirs: {}, c130: {}, ignored: [], warn: [] };
  let cur = null, grp = null, last = 0, i = 0, end = false;
  const num = () => (i < toks.length && INT.test(toks[i][0]) ? [parseInt(toks[i++][0], 10), true] : [last, false]); // scanf %d fails: value stays stale
  const need4 = (what) => Array.from({ length: 4 }, () => { const [v, ok] = num(); if (!ok) throw new Error(`${file}: ${what} needs 4 ints`); return v; });
  while (i < toks.length && !end) {
    const [t, com] = toks[i++];
    if (t === 'Object') {
      const k = toks[i++][0];
      if (!Object.hasOwn(KINDS, k)) throw new Error(`${file} unknown object ${k}`);
      cur = KINDS[k][0]; if (k === 'C130') grp = 0;
      L.units[cur] = [1, 0]; // [active, delay]
    } else if (t === 'ObjectInc') {
      if (cur === null) throw new Error(file);
      cur++; if (grp !== null) grp++;
      L.units[cur] = [1, 0];
    } else if (t === 'Delay') {
      const [v, ok] = num(); last = v;
      L.units[cur] ??= [1, 0]; L.units[cur][1] = v; L.units[cur][0] = 0;
      if (!ok) L.warn.push('Delay without number');
    } else if (C130_INTS.has(t)) {
      let [v, ok] = num();
      if (ok) last = v; else L.warn.push(`${t} without number (stale value used)`);
      if (grp === null) { L.warn.push(`${t} before Object C130`); continue; }
      v = t === 'passes' ? (v === 0 ? 1 : Math.min(v, 127)) : Math.min(v, C130_CAP[t]);
      (L.c130[grp] ??= {})[t] = v;
    } else if (t === 'alternate' || t === 'far') {
      if (grp === null) { L.warn.push(`${t} before Object C130`); continue; }
      (L.c130[grp] ??= {})[t === 'alternate' ? 'alternate_off' : 'far'] = 1;
    }
    else if (t === 'Ammo') L.ammo = need4('Ammo');
    else if (t === 'Aggression') L.aggr = need4('Aggression');
    else if (t === 'Bombers') L.bombers = 1;
    else if (t === 'Daytime') L.daytime = 1;
    else if (t === 'Spotlight') { if (!L.daytime) L.spotlight = 1; } // order dependent: only if Daytime not yet seen
    else if (t === 'Crosshair') L.crosshair = 1;
    else if (t === 'AltGun') L.altgun = 1;
    else if (t === 'AltGun2') L.altgun = 2;
    else if (t === 'End') end = true;
    else if (Object.hasOwn(DIRS, t)) { for (const [g, lo, hi] of GROUPS) if (cur !== null && lo <= cur && cur <= hi) L.dirs[g] = DIRS[t]; }
    else if (com) { /* comment line */ }
    else if (IGNORED_OK.has(t)) L.ignored.push(t);
    else if (INT.test(t)) { /* number whose keyword was commented out: harmless */ }
    else throw new Error(`${file}: unknown token '${t}'`);
  }
  if (!end) throw new Error(`${file}: no End token`);
  if (toks.slice(i).length) throw new Error(`${file}: tokens after End`);
  // ObjectInc is unbounded in the engine: runs past a kind's last slot into unused/foreign slots
  const units = Object.keys(L.units).map(Number);
  const stray = units.filter((u) => !Object.values(KINDS).some(([lo, n]) => lo <= u && u < lo + n)).sort((a, b) => a - b);
  if (stray.length) L.warn.push('slots outside any kind: ' + stray.map((u) => '0x' + u.toString(16)).join(','));
  if (!units.every((u) => u < 0x28a)) throw new Error(file); // 0x28a = engine unit-table size
  if (!L.ammo || !L.aggr) throw new Error(`${file}: missing Ammo/Aggression`);
  return L;
}

// engine counts a slot if active flag==1 or delay>0
const present = (L, lo, n) => Array.from({ length: n }, (_, k) => lo + k).filter((s) => L.units[s] && (L.units[s][0] === 1 || L.units[s][1] > 0)).map((s) => [s, L.units[s][1]]);
const kv = (o) => Object.entries(o).sort(([a], [b]) => (a < b ? -1 : 1)).map(([k, v]) => `${k}=${v}`).join(',');

function summarize(L) {
  const row = { ammo: L.ammo, aggr: L.aggr, day: L.daytime, spot: L.spotlight, cross: L.crosshair, bombers: L.bombers, altgun: L.altgun };
  const W = { TANK: 10, APC1: 6, APC2: 11, APC3: 11, JET: 10, COBRA: 10, CH53: 6 };
  let tot = 0;
  for (const [k, [lo, n]] of Object.entries(KINDS)) {
    if (k === 'BOMBER') continue;
    const u = present(L, lo, n); row['n_' + k] = u.length; row['d_' + k] = u.map(([, d]) => d).join(',');
    if (W[k]) tot += W[k] * u.length;
    else for (const [s] of u) { const c = L.c130[s - lo] ?? {}; tot += (c.troops1 ?? 0) + (c.troops2 ?? 0); } // C130: troops1+troops2 per present slot
  }
  row.threat = tot; row.dirs = kv(L.dirs);
  row.c130 = Object.keys(L.c130).map(Number).sort((a, b) => a - b).map((g) => `${g}:${kv(L.c130[g])}`).join(';');
  row.ignored = L.ignored.join(','); row.warn = L.warn.join(';');
  return row;
}

const d = process.argv[2] || 'out/assets/BH2Game', outp = process.argv[3] || 'out/re/P1-10/levels.tsv';
const files = readdirSync(d).filter((f) => /^Level_\d\d$/.test(f)).sort();
if (files.length !== 99) throw new Error(`expected 99 levels, got ${files.length}`);
const rows = files.map((f) => [f, summarize(parse(path.join(d, f)))]);
const str = (v) => (Array.isArray(v) ? `[${v.join(', ')}]` : String(v)).replaceAll(' ', '');
const cols = Object.keys(rows[0][1]);
mkdirSync(path.dirname(outp), { recursive: true });
writeFileSync(outp, `level\t${cols.join('\t')}\n` + rows.map(([n, r]) => `${n}\t${cols.map((c) => str(r[c])).join('\t')}\n`).join(''));
console.log(`OK: parsed ${rows.length} levels -> ${outp}`);
