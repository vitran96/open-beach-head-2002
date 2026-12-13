// Parse BH2Game/Level_* files for enemy groups, sides, and C130 options.
import fs from 'node:fs';
import { pathToFileURL } from 'node:url';
import { helpOnly } from '../../../scripts/lib.mjs';
const A = 'out/assets/BH2Game';
const KIND = [['TANK',0x25,12,0],['APC1',0x49,4,1],['APC2',0x4d,4,1],['APC3',0x51,4,1],['JET',0x75,16,2],['BOMBER',0x85,9,3],['COBRA',0x8e,12,4],['CH53',0xb2,8,5],['C130',0xd2,8,6]];
const GN = ['TANK','APC','JET','BOMBER','COBRA','CH53','C130'];
const kindOf = s => KIND.find(k => s >= k[1] && s < k[1] + k[2]);
const grp = s => (s >= 0x49 && s < 0x55) ? 1 : (kindOf(s)?.[3] ?? -1);
// same tokenizer as src/assets/tok.h + src/assets/level.c: whitespace words, no comment syntax
export function parse(text) {
  const w = text.split(/\s+/).filter(Boolean); let cur = -1; const side = {}, c130 = {}, groups = new Set();
  for (let i = 0; i < w.length; i++) { const t = w[i];
    if (t === 'End') break;
    if (t === 'Object') { const kn = w[++i]; const e = KIND.find(x => x[0] === kn); cur = e ? e[1] : -1; if (e) groups.add(GN[e[3]]); }
    else if (t === 'ObjectInc') { if (cur >= 0) cur++; if (cur >= 650) cur = -1; }
    else if (cur >= 0 && ['North','South','East','West'].includes(t)) { const g = grp(cur); if (g >= 0) side[GN[g]] = t; }
    else if (cur >= 0xd2 && cur < 0xda && ['passes','troops1','troops2','hdrop','adrop','pdrop','mdrop'].includes(t)) { const v = w[i+1]; if (v !== undefined && !isNaN(Number(v))) i++; (c130[cur - 0xd2] ??= {})[t] = Number(v); }
    else if (cur >= 0xd2 && cur < 0xda && ['alternate','far'].includes(t)) (c130[cur - 0xd2] ??= {})[t] = 1;
  }
  return { side, c130, groups: [...groups] };
}
export const LEVELS = [1,2,3,4,11,12,13,22,24,25,32,36,40,51,55,66,70,79,81,85,95];
export const load = n => parse(fs.readFileSync(`${A}/Level_${String(n).padStart(2,'0')}`, 'latin1'));
if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  helpOnly(import.meta.url);
  const tally = {}, ck = {};
  for (const n of LEVELS) { const p = load(n); const miss = p.groups.filter(g => !p.side[g === 'APC1' || g === 'APC2' || g === 'APC3' ? 'APC' : g]);
    console.log(`L${n}: groups [${p.groups.join(',')}] sides: ${Object.entries(p.side).map(([g, s]) => g + '=' + s).join(' ') || 'none'}${miss.length ? '  (no side keyword: ' + miss.join(',') + ')' : ''}`);
    for (const s of Object.values(p.side)) tally[s] = (tally[s] ?? 0) + 1;
    for (const [i, c] of Object.entries(p.c130)) { console.log(`    C130#${i}: ${JSON.stringify(c)}`); for (const k of Object.keys(c)) (ck[k] ??= new Set()).add(n); } }
  console.log('SIDE tally (group-sides):', JSON.stringify(tally));
  for (const k of ['troops1','troops2','mdrop','far','alternate','passes','hdrop','adrop','pdrop']) console.log(`C130 key ${k}: levels ${[...(ck[k] ?? [])].join(',') || 'none'}`);
}
