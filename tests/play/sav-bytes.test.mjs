// SPEC-UI-084 (row UI-09): our FILE > SAVE into slot 1 writes a 54-byte .sav that matches the original game's
// out/wine/game/Save/00000001.sav field by field. Layout: name[30] (NUL padded), level[10], width[10],
// MouseMode[2], MouseInvert[2]; the last four are NUL-terminated decimal text in zero-padded fields.
// The original save was written with name AAAA, level 1, width 800, MouseMode 0, MouseInvert 1.
import { it } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { startGame, stopGame } from './lib/game.mjs';
import { root } from '../../tools/trace/shotpair.mjs';

const ORIG = path.join(root, 'out/wine/game/Save/00000001.sav');
const FIELDS = [['name', 0, 30], ['level', 30, 10], ['width', 40, 10], ['MouseMode', 50, 2], ['MouseInvert', 52, 2]];
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// Byte-level diff of two .sav buffers: one entry per differing offset, tagged with its field.
export function savDiff(a, b) {
  const out = [];
  if (a.length !== 54 || b.length !== 54) out.push(`length ${a.length} vs ${b.length} (want 54)`);
  for (let i = 0; i < Math.min(a.length, b.length); i++) {
    if (a[i] === b[i]) continue;
    const f = FIELDS.find(([, o, l]) => i >= o && i < o + l)?.[0] ?? '?';
    out.push(`offset ${i} (${f}): 0x${a[i].toString(16).padStart(2, '0')} vs 0x${b[i].toString(16).padStart(2, '0')}`);
  }
  return out;
}

// Mutation self-test: a copy of the original with one changed byte must be reported, or the comparison proves nothing.
it('sav-bytes-mutation: a changed byte in a copy of the original fails the comparison', { skip: fs.existsSync(ORIG) ? false : `original save absent: ${ORIG}` }, () => {
  const orig = fs.readFileSync(ORIG);
  assert.deepEqual(savDiff(orig, Buffer.from(orig)), [], 'identical copy: no difference');
  const mut = Buffer.from(orig); mut[41] = 0x36;   // width "800" -> "600" in the copy
  const d = savDiff(orig, mut);
  assert.ok(d.some((s) => s.startsWith('offset 41 (width)')), `mutated offset 41 reported: ${d.join('; ')}`);
});

let g, dir, prevEnv;

it('sav-bytes: ours saves level 1 into slot 1 and matches the original 54-byte save', { skip: fs.existsSync(ORIG) ? false : `original save absent: ${ORIG}` }, async (t) => {
  dir = fs.mkdtempSync(path.join(os.tmpdir(), 'obh-sav-'));
  prevEnv = [process.env.BH_CONFIG_DIR, process.env.BH_SAVE_DIR];
  process.env.BH_CONFIG_DIR = process.env.BH_SAVE_DIR = dir;   // ini and .sav land here, not in the user's folders
  // Settings the original save reflects: 800 wide, loose mouse (MouseInvert 1), normal mouse (MouseMode 0), level 1.
  fs.writeFileSync(path.join(dir, 'obh.ini'), '[SETTINGS]\nResolution=1\nMouseMode=0\nMouseInvert=1\n[PLAYER]\nLevel=1\n');
  try {
    g = await startGame({ ui: true, size: '640x480' }, t);
    const ui = async () => (await g.state()).ui;
    const click = async (x, y) => { await g.call('mouse', { x, y, action: 'press' }); await g.step(1); };
    await g.call('ui', { screen: 'main' }); await g.step(300);
    await click(165, 19); await g.step(120);                     // FILE pull-down
    await click(300, 184); await g.step(120);                    // FILE > SAVE GAME row (ui-flow ddRow(172, 0))
    assert.equal((await ui()).screen, 'save', 'SAVE screen opened');
    await click(135, 133); assert.equal((await ui()).slot_sel, 0, 'slot 1 picked');
    for (const k of ['A', 'A', 'A', 'A']) { await g.call('key', { key: k }); await g.step(1); }
    assert.equal((await ui()).text, 'AAAA', 'name typed');
    await click(202, 421); await g.step(5);                      // SAVE
    const out = path.join(dir, '00000001.sav');
    for (let i = 0; i < 100 && !fs.existsSync(out); i++) await sleep(50);
    assert.ok(fs.existsSync(out), 'SAVE wrote 00000001.sav');
    const diffs = savDiff(fs.readFileSync(ORIG), fs.readFileSync(out));
    assert.deepEqual(diffs, [], `our .sav differs from the original: ${diffs.join('; ')}`);
  } finally {
    await stopGame(g, t); g = undefined;
    for (const [i, k] of ['BH_CONFIG_DIR', 'BH_SAVE_DIR'].entries()) if (prevEnv[i] === undefined) delete process.env[k]; else process.env[k] = prevEnv[i];
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
