// Guard: EVNAME in src/ctl.c must list GameEventType (include/obh/game.h) in the same order (docs/lessons.md L1).
import { readFileSync } from 'node:fs';
const strip = (s) => s.replace(/\/\*[\s\S]*?\*\//g, '').replace(/\/\/.*$/gm, '');
const h = strip(readFileSync(new URL('../include/obh/game.h', import.meta.url), 'utf8'));
const c = readFileSync(new URL('../src/ctl.c', import.meta.url), 'utf8');
const body = /typedef enum \{([^}]*EV_SND_MG[^}]*)\} GameEventType/.exec(h)?.[1];
const names = /EVNAME\[\] = \{([^}]*)\}/.exec(c)?.[1];
if (!body || !names) { console.error('check-event-names: enum or EVNAME not found'); process.exit(2); }
const en = body.split(',').map((s) => s.trim().replace(/^EV_/, '').toLowerCase()).filter(Boolean);
const nm = [...names.matchAll(/"([^"]+)"/g)].map((m) => m[1]);
if (en.join() !== nm.join()) { console.error(`check-event-names: mismatch\n enum: ${en}\n EVNAME: ${nm}`); process.exit(1); }
console.log(`check-event-names: ${en.length} events match`);
