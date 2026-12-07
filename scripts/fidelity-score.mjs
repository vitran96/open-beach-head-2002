// Fidelity score of the port against the original (spec/fidelity/README.md, SPEC-FID-001..004).
// node scripts/fidelity-score.mjs [--gate] [--check] [scorecard.tsv]
//   no flag: print the score; --check: format errors only (ctest); --gate: exit 1 unless the v1.0 gate holds.
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

export const CREDIT = { match: 1, partial: 0.5, differ: 0, unchecked: 0 };
// accepted = a difference the maintainer decided is right (SPEC-FID-003): left out of the area's item count.
export const ACCEPTED = 'accepted';
export const GATE = { total: 0.9, area: 0.75 };

// Lines: "#weight<TAB>area<TAB>N" or "id<TAB>area<TAB>item<TAB>status<TAB>evidence"; status is a CREDIT key or a fraction 0..1.
export function parse(text) {
  const weights = {}, items = [], errors = [], ids = new Set();
  text.split('\n').forEach((line, i) => {
    const c = line.split('\t').map((s) => s.trim()), at = `line ${i + 1}`;
    if (!line.trim() || (line.startsWith('#') && c[0] !== '#weight')) return;
    if (c[0] === '#weight') { const w = Number(c[2]); if (!c[1] || !(w > 0)) errors.push(`${at}: bad weight`); else weights[c[1]] = w; return; }
    if (c[0] === 'id') return;   // header row
    const [id, area, item, status, evidence = ''] = c;
    const credit = status === ACCEPTED ? 0 : status in CREDIT ? CREDIT[status] : /^(0(\.\d+)?|1(\.0+)?)$/.test(status ?? '') ? Number(status) : NaN;
    if (c.length < 4 || !id || !item) errors.push(`${at}: needs id, area, item, status, evidence`);
    else if (ids.has(id)) errors.push(`${at}: duplicate id ${id}`);
    else if (Number.isNaN(credit)) errors.push(`${at}: ${id}: status "${status}" is not match/partial/differ/accepted/unchecked or 0..1`);
    else if (status === 'match' && /accepted/i.test(evidence)) errors.push(`${at}: ${id}: a match row cannot carry an accepted difference; split it into an accepted row`);
    else if (status !== 'unchecked' && !evidence) errors.push(`${at}: ${id}: status ${status} needs evidence`);
    ids.add(id);
    items.push({ id, area, item, status, evidence, credit: credit || 0 });
  });
  for (const it of items) if (!(it.area in weights)) errors.push(`${it.id}: area "${it.area}" has no #weight line`);
  for (const a of Object.keys(weights)) if (!items.some((it) => it.area === a)) errors.push(`area "${a}" has no items`);
  return { weights, items, errors };
}

// Each area's weight is split evenly over its items, so adding small items cannot inflate an area.
export function score({ weights, items }) {
  const total = Object.values(weights).reduce((s, w) => s + w, 0);
  const areas = Object.entries(weights).map(([name, w]) => {
    const its = items.filter((it) => it.area === name && it.status !== ACCEPTED);
    const s = its.reduce((a, it) => a + it.credit, 0) / its.length;
    const checked = its.filter((it) => it.status !== 'unchecked').length;
    return { name, weight: w, n: its.length, checked, score: s };
  });
  const sum = areas.reduce((a, x) => a + x.score * x.weight, 0) / total;
  const pass = sum >= GATE.total && areas.every((a) => a.score >= GATE.area);
  return { areas, total: sum, pass };
}

const pct = (x) => `${(x * 100).toFixed(1)}%`;
if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const args = process.argv.slice(2), file = args.find((a) => !a.startsWith('--')) ?? new URL('../spec/fidelity/scorecard.tsv', import.meta.url);
  const card = parse(readFileSync(file, 'utf8'));
  if (card.errors.length) { console.error(`fidelity-score: ${card.errors.length} error(s)\n ${card.errors.join('\n ')}`); process.exit(2); }
  const r = score(card);
  if (args.includes('--check')) { console.log(`fidelity-score: ${card.items.length} items, format ok`); process.exit(0); }
  console.log('| area | weight | items | checked | score |\n|---|---|---|---|---|');
  for (const a of r.areas) console.log(`| ${a.name} | ${a.weight} | ${a.n} | ${a.checked} | ${pct(a.score)}${a.score < GATE.area ? ' (below 75%)' : ''} |`);
  const n = card.items.length, chk = card.items.filter((it) => it.status !== 'unchecked').length;
  console.log(`\nfidelity: ${pct(r.total)} (v1.0 gate: ${pct(GATE.total)} total and every area ${pct(GATE.area)}) - ${r.pass ? 'PASS' : 'not yet'}; ${chk}/${n} items checked, unchecked items score 0`);
  if (args.includes('--gate') && !r.pass) process.exit(1);
}
