// SPEC-UI-100..104: every front-end screen is reachable by its real control, the transitions end, back / Esc work, each screen is drawn,
// and the picture stays near our own recorded golden (tests/play/ui-flow.golden.json, coarse numbers only, no art).
// The front-end clock is fixed at 1/60 s per stepped frame while the control channel is paused (SPEC-DEBUG-085), so waits are step counts.
//   UPDATE_GOLDEN=1 node --test tests/play/ui-flow.test.mjs   rewrites the golden from the current output
//   UI_GOLDEN_TOL=8  mean absolute luminance / colour difference (0..255) allowed against the golden
// Optional: when out/trace/shot-b6-ui-<name>/orig.png exists (original captures, never committed) the shot must be within PAIR_LIMIT percent pixel diff of it.
import { it, beforeEach, afterEach } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { startGame, stopGame } from './lib/game.mjs';
import { decodePng, pngDiff } from '../../scripts/png.mjs';
import { diffShotBuffers, root } from '../../tools/trace/shotpair.mjs';

const GOLDEN = path.join(root, 'tests/play/ui-flow.golden.json');
const TOL = +(process.env.UI_GOLDEN_TOL ?? 8);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let g, dir;
beforeEach(async (t) => {
  dir = fs.mkdtempSync(path.join(os.tmpdir(), 'obh-flow-'));   // ini and .sav files land here, not in the user's folders
  g = await startGame({ ui: true, size: '640x480', cfgDir: dir, saveDir: dir }, t);
});
afterEach(async (t) => {
  await stopGame(g, t);
  fs.rmSync(dir, { recursive: true, force: true });
});

// ---- driving ----
const ui = async () => (await g.state()).ui;
const park = () => g.call('mouse', { x: 1, y: 240, action: 'move' });      // on the frame border: no hit area, no hover tint
const click = async (x, y) => { await g.call('mouse', { x, y, action: 'press' }); await g.step(1); };
const key = async (k) => { await g.call('key', { key: k }); await g.step(1); };
// Step until no transition runs (and the pull-down sheet has faded in); returns the frames it took.
async function settle(max = 200) {
  for (let n = 0; n <= max; n += 5) {
    const u = await ui();
    if (u.trans === 0 && (u.screen !== 'main' || u.fade <= 0)) { await g.step(30); return n + 30; }   // 30 more: arrows (0.4 s ramp) are up
    await g.step(5);
  }
  throw new Error(`transition still running after ${max} frames: ${JSON.stringify(await ui())}`);
}
async function expect(screen, extra = {}, what = '') {
  const frames = await settle(); const u = await ui();
  assert.equal(u.screen, screen, `${what}: screen`);
  for (const [k, v] of Object.entries(extra)) assert.equal(u[k], v, `${what}: ${k} (${JSON.stringify(u)})`);
  return frames;
}
// Hit centres (SPEC-UI-060, 060b, 071, 072, 073, 092, 082).
const BAR = { file: [165, 19], options: [242, 19], credits: [319, 19], help: [396, 19], quit: [473, 19], weapons: [219, 461], play: [322, 461], scores: [425, 461] };
const SLOT = [[202, 58], [438, 58], [202, 421], [438, 421]];      // corner icon label boxes, 0 top-left .. 3 bottom-right (EXIT / CANCEL)
const ddRow = (first, i) => [300, first + 26 * i + 12];
const ARROW = { prev: [80, 241], next: [559, 241] };
const TITLE = { credits: [575, 290], exit: [40, 431], help: [165, 440], play: [320, 440], load: [510, 440] };
const CELL = (i) => [141 + 123 * (i % 3) + 56, 87 + [0, 105, 211][Math.floor(i / 3)] + 47];

// ---- picture metrics ----
function metrics(png) {
  const { w, h, bpp, data } = decodePng(png);
  const lum = (o) => 0.299 * data[o] + 0.587 * data[o + 1] + 0.114 * data[o + 2];
  const quad = [0, 1, 2, 3].map((q) => {
    const x0 = (q % 2) * (w / 2), y0 = Math.floor(q / 2) * (h / 2), s = [0, 0, 0];
    for (let y = y0; y < y0 + h / 2; y++) for (let x = x0; x < x0 + w / 2; x++) for (let c = 0; c < 3; c++) s[c] += data[(y * w + x) * bpp + c];
    return s.map((v) => Math.round(v / ((w / 2) * (h / 2))));
  });
  const grid = [];   // 16 x 12 cells of mean luminance
  for (let gy = 0; gy < 12; gy++) for (let gx = 0; gx < 16; gx++) {
    let s = 0, n = 0;
    for (let y = gy * h / 12; y < (gy + 1) * h / 12; y++) for (let x = gx * w / 16; x < (gx + 1) * w / 16; x++) { s += lum((y * w + x) * bpp); n++; }
    grid.push(Math.round(s / n));
  }
  const mean = grid.reduce((a, b) => a + b) / grid.length;
  const sd = Math.sqrt(grid.reduce((a, b) => a + (b - mean) ** 2, 0) / grid.length);
  return { quad, grid: grid.map((v) => v.toString(16).padStart(2, '0')).join(''), sd, range: Math.max(...grid) - Math.min(...grid) };
}
const mad = (a, b) => a.reduce((s, v, i) => s + Math.abs(v - b[i]), 0) / a.length;
const gridNums = (hex) => hex.match(/../g).map((x) => parseInt(x, 16));

const shots = {};      // name -> metrics, in visiting order
let lastName = null, lastPng = null;
const NOGOLDEN = new Set(['vehdata']);   // the model turns with wall-clock time
async function look(name) {
  await park(); await g.step(2);
  const p = await g.shot(name), png = fs.readFileSync(p), m = metrics(png);
  assert.ok(m.sd > 3 && m.range > 20, `${name}: picture is blank (luminance sd ${m.sd.toFixed(1)}, range ${m.range})`);
  if (lastName) { const d = diffShotBuffers(lastPng, png).diffPct; assert.ok(d > 1, `${name}: identical to the previous screen ${lastName} (${d} % of the pixels differ)`); }
  shots[name] = m; lastName = name; lastPng = png;
  const orig = path.join(root, `out/trace/shot-b6-ui-${ORIG[name]}/orig.png`);
  if (ORIG[name] && fs.existsSync(orig)) {
    const d = diffShotBuffers(fs.readFileSync(orig), png);
    if (d.sizeMatch) assert.ok(d.diffPct <= PAIR_LIMIT, `${name}: ${d.diffPct} % of the pixels differ from the original capture`);
  }
}
const PAIR_LIMIT = 3;   // SPEC-UI-112: without the half pixel the title is at 5.5 %
const ORIG = { title: 'title', main_file: 'file', main_options: 'options', main_help: 'help', video: 'video', audio: 'audio', controls: 'controls', slides_overview: 'overview',
  vehlist: 'weapons', scores: 'scores', slides_credits: 'credits', final: 'final' };
function goldenCheck() {
  if (process.env.UPDATE_GOLDEN) {
    const out = Object.fromEntries(Object.entries(shots).filter(([k]) => !NOGOLDEN.has(k)).map(([k, m]) => [k, { quad: m.quad, grid: m.grid }]));
    fs.writeFileSync(GOLDEN, JSON.stringify({ note: 'Our own output (coarse numbers: 4 quadrant mean colours + 16x12 luminance grid, 2 hex digits per cell). No original art. Regenerate: UPDATE_GOLDEN=1 node --test tests/play/ui-flow.test.mjs', shots: out }, null, 1) + '\n');
    return;
  }
  const gold = JSON.parse(fs.readFileSync(GOLDEN, 'utf8')).shots;
  for (const [k, m] of Object.entries(shots)) {
    if (NOGOLDEN.has(k)) continue;
    assert.ok(gold[k], `${k}: no golden entry (run with UPDATE_GOLDEN=1)`);
    const dq = mad(m.quad.flat(), gold[k].quad.flat()), dg = mad(gridNums(m.grid), gridNums(gold[k].grid));
    assert.ok(dq <= TOL && dg <= TOL, `${k}: differs from the golden (quadrant colours ${dq.toFixed(1)}, luminance grid ${dg.toFixed(1)}, tolerance ${TOL})`);
  }
}

// ---- tests ----
it('ui-flow-walk: every screen by its real control, back and Esc, each drawn', async () => {
  assert.equal((await ui()).screen, 'intro');
  await click(320, 240);                                                       // a click skips the intro
  await expect('title', {}, 'intro skipped'); await look('title');
  await g.call('mouse', { x: 320, y: 440, action: 'move' }); assert.equal((await ui()).hover, 503, 'PLAY hovered on the title');

  // title CREDITS -> credits deck (5 pages), arrows forward and back, stops at both ends
  await click(...TITLE.credits);
  const frames = await expect('slides', { deck: 'credits', page: 0, dropdown: 0 }, 'title CREDITS');
  assert.ok(frames <= 120, `title -> credits took ${frames} frames`);
  await look('slides_credits');
  await click(...ARROW.prev); assert.equal((await ui()).page, 0, 'no page before the first');
  for (let p = 1; p <= 4; p++) { await click(...ARROW.next); assert.equal((await ui()).page, p, `credits next -> ${p}`); await g.step(30); }
  await click(...ARROW.next); assert.equal((await ui()).page, 4, 'credits stop at the last page');
  await look('slides_credits_last');
  await click(...ARROW.prev); assert.equal((await ui()).page, 3, 'credits prev');
  await key('ESCAPE'); await expect('main', { dropdown: 1 }, 'leaving credits lights FILE (SPEC-UI-096)');
  await key('ESCAPE'); await look('main');

  // main: pull-downs open, one at a time; a click beside the rows keeps them open, Esc closes
  await click(...BAR.file); await expect('main', { dropdown: 1 }, 'FILE'); await look('main_file');
  await click(...BAR.options); await expect('main', { dropdown: 2 }, 'OPTIONS replaces FILE'); await look('main_options');
  await click(...BAR.help); await expect('main', { dropdown: 3 }, 'HELP'); await look('main_help');
  await click(320, 400); assert.equal((await ui()).dropdown, 3, 'a click beside the rows keeps them open');
  await key('ESCAPE'); assert.equal((await ui()).dropdown, 0, 'Esc closes the pull-down'); assert.equal((await ui()).screen, 'main');

  // FILE -> Save, Load
  await click(...BAR.file); await settle(); await click(...ddRow(172, 0));
  await expect('save', {}, 'FILE > Save game'); await look('save');
  await click(...SLOT[3]); await expect('main', {}, 'CANCEL leaves save');
  await click(...BAR.file); await settle(); await click(...ddRow(172, 1));
  await expect('load', {}, 'FILE > Load game'); await look('load');
  await key('ESCAPE'); await expect('main', {}, 'Esc leaves load');

  // OPTIONS -> video, audio, controls
  for (const [row, name] of [[0, 'video'], [1, 'audio'], [2, 'controls']]) {
    await click(...BAR.options); await settle(); await click(...ddRow(198, row));
    await expect(name, { dropdown: 0 }, `OPTIONS > ${name}`); await look(name);
    await click(...SLOT[3]); await expect('main', { dropdown: 2 }, `EXIT leaves ${name}, OPTIONS is open again`);
  }

  // HELP -> controls deck (mouse / key / joy icons), overview (5 pages), interface (2 icons)
  await click(...BAR.help); await settle(); await click(...ddRow(198, 0));
  await expect('slides', { deck: 'controls', sub_page: 0 }, 'HELP > controls'); await look('slides_mouse');
  await click(...SLOT[1]); assert.equal((await ui()).sub_page, 1, 'KEYBOARD icon'); await look('slides_keys');
  await click(...SLOT[2]); assert.equal((await ui()).sub_page, 2, 'JOYSTICK icon'); await look('slides_joy');
  await click(...SLOT[0]); assert.equal((await ui()).sub_page, 0, 'MOUSE icon');
  await key('ESCAPE'); await expect('main', {}, 'Esc leaves the controls deck');
  await click(...BAR.help); await settle(); await click(...ddRow(198, 1));
  await expect('slides', { deck: 'overview', page: 0 }, 'HELP > overview'); await look('slides_overview');
  for (let p = 1; p <= 4; p++) { await click(...ARROW.next); assert.equal((await ui()).page, p, `overview next -> ${p}`); await g.step(30); }
  await click(...ARROW.next); assert.equal((await ui()).page, 4, 'overview stops at the last page');
  for (let p = 3; p >= 0; p--) { await click(...ARROW.prev); assert.equal((await ui()).page, p, `overview prev -> ${p}`); await g.step(30); }
  await click(...ARROW.prev); assert.equal((await ui()).page, 0, 'overview stops at the first page');
  await click(...SLOT[3]); await expect('main', {}, 'EXIT leaves overview');
  await click(...BAR.help); await settle(); await click(...ddRow(198, 2));
  await expect('slides', { deck: 'interface', sub_page: 0 }, 'HELP > interface'); await look('slides_interface');
  await click(...SLOT[1]); assert.equal((await ui()).sub_page, 1, 'GAME icon'); await look('slides_gamescreen');
  await click(...SLOT[0]); assert.equal((await ui()).sub_page, 0, 'INTERFACE icon');
  await click(...SLOT[3]); await expect('main', {}, 'EXIT leaves interface');

  // CREDITS button, WEAPONS CHART (vehicle list and the nine data pages), SCORE CHART
  await click(...BAR.credits); await expect('slides', { deck: 'credits' }, 'CREDITS button');
  await click(...BAR.scores); await expect('scores', {}, 'a bar click on a sub-screen closes the doors and opens the page (SPEC-UI-096a)');
  await click(...BAR.scores); await g.step(5); assert.equal((await ui()).screen, 'scores', 'the lit bar button is skipped (SPEC-UI-096a)');
  await click(...BAR.weapons); await expect('vehlist', {}, 'WEAPONS CHART'); await look('vehlist');
  await g.call('mouse', { x: CELL(4)[0], y: CELL(4)[1], action: 'move' }); assert.equal((await ui()).hover, 404, 'cell 4 hovered');
  for (let i = 0; i < 9; i++) {
    await click(...CELL(i)); await settle();
    assert.deepEqual([(await ui()).screen, (await ui()).vehicle], ['vehdata', i], `vehicle cell ${i}`);
    if (i === 0) {
      await look('vehdata');
      await click(...ARROW.prev); assert.equal((await ui()).vehicle, 0, 'vehdata prev clamped at 0');
      await click(...ARROW.next); assert.equal((await ui()).vehicle, 1, 'vehdata next -> 1');
      await click(...ARROW.prev); assert.equal((await ui()).vehicle, 0, 'vehdata prev -> 0');
    } else if (i === 8) {
      await click(...ARROW.next); assert.equal((await ui()).vehicle, 8, 'vehdata next clamped at 8');
    }
    if (i % 2) await key('ESCAPE'); else await click(...SLOT[3]);
    await expect('vehlist', { dropdown: 0 }, `EXIT / Esc leaves vehicle ${i} for the list`);
  }
  await click(...SLOT[3]); await expect('main', { dropdown: 1 }, 'EXIT leaves the vehicle list, FILE is lit');
  await click(...BAR.scores); await expect('scores', { rank: -1 }, 'SCORE CHART'); await look('scores');
  await key('ESCAPE'); await expect('main', { dropdown: 1 }, 'Esc leaves the scores, FILE is lit');

  // title is reachable again only through a run; QUIT -> final card -> the game ends by itself
  await click(...BAR.quit);
  const qf = await expect('final', {}, 'QUIT'); assert.ok(qf <= 150, `QUIT -> final took ${qf} frames`);
  await look('final');
  goldenCheck();
  await g.call('step', { n: 200 }, 4000).catch(() => {});                       // the card ends the program after 3 s
  for (let i = 0; i < 50 && !g.exited(); i++) await sleep(100);
  assert.ok(g.exited(), 'the final card ends the program');
});

it('ui-flow-options: toggles change, survive leaving the page, and reach the ini at quit', async () => {
  await g.call('ui', { screen: 'main' }); await settle();
  const open = async (row, first = 198) => { await click(...BAR.options); await settle(); await click(...ddRow(first, row)); await settle(); };
  await open(1);                                                              // audio: music on / off, sound on / off (rows y 172 + 26 i)
  await click(...ddRow(172, 1)); assert.equal((await ui()).music, 0, 'music off'); await click(...ddRow(172, 0)); assert.equal((await ui()).music, 1, 'music on');
  await click(...ddRow(172, 3)); assert.equal((await ui()).fx, 0, 'sound off'); await click(...ddRow(172, 2)); assert.equal((await ui()).fx, 1, 'sound on');
  await click(...ddRow(172, 1)); await click(...ddRow(172, 3));
  await click(...SLOT[3]); await settle();
  await open(1); assert.deepEqual([(await ui()).music, (await ui()).fx], [0, 0], 'audio rows persist after leaving the page');
  await click(...SLOT[3]); await settle();
  await open(2);                                                              // controls: normal / reverse, loose / tight
  await click(...ddRow(172, 1)); assert.equal((await ui()).mouse_mode, 1, 'reverse'); await click(...ddRow(172, 0)); assert.equal((await ui()).mouse_mode, 0, 'normal');
  await click(...ddRow(172, 2)); assert.equal((await ui()).mouse_invert, 1, 'loose'); await click(...ddRow(172, 3)); assert.equal((await ui()).mouse_invert, 0, 'tight');
  await click(...ddRow(172, 1)); await click(...ddRow(172, 2));
  await click(...SLOT[3]); await settle();
  await open(0);                                                              // video: 640, 800, 1024 (rows y 198 + 26 i)
  for (const r of [1, 2, 0]) { await click(...ddRow(198, r)); assert.equal((await ui()).resolution, r, `video row ${r}`); }
  await click(...ddRow(198, 2));
  await click(...SLOT[3]); await settle();
  await g.call('quit', {}, 3000).catch(() => {});
  for (let i = 0; i < 50 && !g.exited(); i++) await sleep(100);
  const ini = fs.readFileSync(path.join(dir, 'obh.ini'), 'utf8');
  for (const re of [/Music=0/, /Fx=0/, /MouseMode=1/, /MouseInvert=1/, /Resolution=2/]) assert.match(ini, re, 'ini at quit');
});

it('ui-flow-save-load-scores: slots, name entry, scores chart', async () => {
  await g.call('ui', { screen: 'main' }); await settle();
  await click(...BAR.file); await settle(); await click(...ddRow(172, 0)); await expect('save', {}, 'save');
  await click(...SLOT[2]); await expect('main', { dropdown: 1 }, 'SAVE with no slot picked leaves'); assert.ok(!fs.readdirSync(dir, { recursive: true }).some((f) => /\.sav$/i.test(f)), 'and writes nothing');
  await click(...ddRow(172, 0)); await expect('save', {}, 'save again');
  await click(135, 133); assert.equal((await ui()).slot_sel, 0, 'slot 0 picked');
  for (const k of ['A', 'B', 'C']) await key(k);
  assert.equal((await ui()).text, 'ABC', 'typed name');
  await key('BACKSPACE'); assert.equal((await ui()).text, 'AB', 'backspace');
  await click(...SLOT[2]); await g.step(5);
  assert.ok(fs.existsSync(path.join(dir, 'SAVE', '00000001.sav')) || fs.readdirSync(dir, { recursive: true }).some((f) => /\.sav$/i.test(f)), 'SAVE writes the .sav');
  await expect('main', { dropdown: 1 }, 'SAVE leaves the page');
  await click(...BAR.file); await settle(); await click(...ddRow(172, 1)); await expect('load', {}, 'load');
  assert.equal((await ui()).slot_sel, 0, 'the slot stays picked (0x427968)');
  await click(135, 133); assert.equal((await ui()).slot_sel, 0, 'saved slot picked on the load screen');
  await click(...SLOT[3]); await expect('main', {}, 'CANCEL leaves load');
  // the name-entry chart opens only after a death; reach it by the debug jump, then use the real keys
  await g.call('ui', { screen: 'name' }); await settle();
  assert.equal((await ui()).screen, 'scores'); assert.ok((await ui()).rank >= 0, 'edit mode');
  for (const k of ['Z', 'Q']) await key(k);
  assert.match((await ui()).text, /ZQ$/, 'name typed in the new row');
  await key('ENTER'); await expect('scores', { rank: -1 }, 'ENTER commits the name in place (MD-4A)');
  await click(...SLOT[3]); await expect('main', {}, 'EXIT leaves view-mode scores');
  await click(...BAR.weapons); await expect('vehlist', {}, 'WEAPONS CHART'); await click(...SLOT[3]); await expect('main', {});
  await click(...BAR.scores); await expect('scores', {}, 'score chart again');
  await click(...SLOT[2]); await expect('main', {}, 'SAVE in view mode leaves');
});

it('ui-flow-title-buttons: HELP, LOAD GAME, EXIT, PLAY', async () => {
  await click(320, 240); await settle();
  await click(...TITLE.help); await expect('main', { dropdown: 3 }, 'title HELP opens the HELP pull-down');
  await g.call('ui', { screen: 'title' }); await settle();
  await click(...TITLE.load); await expect('main', { dropdown: 1 }, 'title LOAD GAME opens the FILE pull-down');
  await g.call('ui', { screen: 'title' }); await settle();
  await click(...TITLE.exit); await expect('final', {}, 'title EXIT');
  await g.call('step', { n: 200 }, 4000).catch(() => {});                   // the card ends the program after 3 s
  for (let i = 0; i < 50 && !g.exited(); i++) await sleep(100);
  assert.ok(g.exited(), 'EXIT ends the program');
});

it('ui-flow-play: PLAY starts the level, Esc returns to the front-end', async () => {
  await g.call('ui', { screen: 'main' }); await settle();
  await click(...BAR.play);
  let steps = 0;
  while ((await g.state()).screen === 'menu' && steps < 300) { await g.step(5); steps += 5; }
  assert.ok(steps < 300, 'PLAY never reached the level');
  assert.equal((await g.state()).screen, 'play', 'the level is running');
  await g.step(10); await key('ESCAPE'); await g.step(5);
  assert.equal((await g.state()).screen, 'menu', 'Esc back to the front-end');
  assert.equal((await ui()).screen, 'main', 'main screen after the run');
});

it('ui-flow-rul06-rul11: Esc skips scores on qualifying chart; gameplay death enters scores with score=level', async (t) => {
  await stopGame(g);
  fs.writeFileSync(path.join(dir, 'obh.ini'), Array.from({ length: 10 }, (_, i) => `Score${String(i + 1).padStart(2, '0')}=0`).join('\n') + '\n');
  g = await startGame({ ui: true, size: '640x480', cfgDir: dir, saveDir: dir }, t);
  const startPlay = async () => {
    await g.call('ui', { screen: 'main' }); await settle();
    await click(...BAR.play);
    await g.waitUntil(async () => (await g.state()).screen === 'play', 300, 5);
  };
  await startPlay();
  await g.step(5); await key('ESCAPE');
  await g.waitUntil(async () => (await g.state()).screen === 'menu', 60, 5);
  assert.equal((await ui()).screen, 'main', 'RUL-06: Esc stays off scores on all-0 chart');
  assert.equal((await ui()).rank, -1, 'RUL-06: no chart entry on Esc');
  await startPlay();
  await g.cheat('set_shield', { value: 0 });
  await g.waitUntil(async () => (await g.state()).screen === 'menu', 250, 10);
  await g.waitUntil(async () => (await ui()).screen === 'scores', 120, 5);
  await settle();
  assert.equal((await ui()).screen, 'scores', 'RUL-11: gameplay death enters scores without debug jump');
  assert.equal((await ui()).rank, 0, 'RUL-11: level 1 qualifies at rank 0 on all-0 chart');
  assert.equal((await ui()).text, '', 'the name row starts empty');
  for (const k of ['Z', 'Q']) await key(k);
  await key('ENTER'); await expect('scores', { rank: -1 }, 'ENTER commits the name in place (MD-4A)');
  await click(...SLOT[3]); await expect('main', {}, 'EXIT leaves view-mode scores');
  await g.call('quit', {}, 3000).catch(() => {});
  for (let i = 0; i < 50 && !g.exited(); i++) await sleep(100);
  const ini = fs.readFileSync(path.join(dir, 'obh.ini'), 'utf8');
  assert.match(ini, /Score01=1\b/, 'RUL-11: score = level 1');
  assert.match(ini, /Name01=ZQ\b/, 'RUL-11: entered name saved');
});
