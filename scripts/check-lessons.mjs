// Fails when two lesson headings in docs/lessons.md share an ID (docs/lessons.md L37/L38 renumbering).
import { readFileSync } from 'node:fs';

const text = readFileSync(new URL('../docs/lessons.md', import.meta.url), 'utf8');
const seen = new Set();
let dup = false;
for (const m of text.matchAll(/^## (L\d+)\b/gm)) {
  if (seen.has(m[1])) { console.error(`duplicate lesson ID: ${m[1]}`); dup = true; }
  seen.add(m[1]);
}
if (dup) process.exit(1);
console.log('lessons ok');
