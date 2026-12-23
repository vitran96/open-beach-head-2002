#!/usr/bin/env node
// Capture 640x480 front-end screenshots of original BH2002.exe / bh2.ews under Xvfb + Wine + xdotool.
// Outputs stay in out/ref/menu-*.png (gitignored). Never modifies out/wine/game.
//   node tools/wine-ref/menu-shots.mjs [--out DIR] [--timeout SECONDS]
import { spawn, spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, openSync, readFileSync, rmSync, statSync, writeFileSync, writeSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { has, SOFT_GPU } from '../../scripts/lib.mjs';
import { decodePng } from '../../scripts/png.mjs';

export function inspectPng(buf) {
  const { w, h, bpp, data } = decodePng(buf);
  const n = w * h;
  let sum = 0, uniform = true;
  const r0 = data[0], g0 = data[1], b0 = data[2];
  for (let p = 0; p < n; p++) {
    const o = p * bpp;
    const r = data[o], g = data[o + 1], b = data[o + 2];
    sum += (r + g + b) / (3 * 255);
    if (uniform && (r !== r0 || g !== g0 || b !== b0)) uniform = false;
  }
  return { w, h, uniform, mean1000: (sum / n) * 1000 };
}

export function assertCapturedPngValid(pngPath, label = path.basename(pngPath)) {
  const stats = inspectPng(readFileSync(pngPath));
  if (stats.uniform) throw new Error(`${label}: captured PNG is all one colour`);
  if (stats.mean1000 <= 1.5) throw new Error(`${label}: captured PNG is blank/black (mean*1000=${stats.mean1000.toFixed(3)})`);
  return stats;
}

export const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');

// 640x480 canvas click sequence grounded in spec/ui/frontend.md (SPEC-UI-060, 060b, 070, 071, 082).
export const MENU_STEPS = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },                    // left click skips intro (SPEC-UI-081)
  { name: 'title', waitMs: 2500, shot: 'title.png', action: ['click', 505, 448] },     // LOAD GAME -> entrance + FILE pull-down
  { name: 'file', waitMs: 2200, shot: 'file.png', action: ['click', 242, 19] },         // open OPTIONS pull-down (clicking FILE again does not close it)
  { name: 'options', waitMs: 900, shot: 'options.png', action: ['click', 318, 211] },   // Video page
  { name: 'video', waitMs: 900, shot: 'video.png', action: ['click', 438, 421] },       // EXIT -> main
  // The original has no click that closes a pull-down; 'main' is the screen reached by leaving a sub-screen.
  { name: 'opt-audio-1', waitMs: 2200, shot: 'main.png', action: ['click', 242, 19] },
  { name: 'opt-audio-2', waitMs: 400, action: ['click', 318, 237] },                    // Audio page
  { name: 'audio', waitMs: 900, shot: 'audio.png', action: ['click', 438, 421] },       // EXIT -> main
  { name: 'opt-ctl-1', waitMs: 900, action: ['click', 242, 19] },
  { name: 'opt-ctl-2', waitMs: 400, action: ['click', 318, 263] },                      // Controls page
  { name: 'controls', waitMs: 900, shot: 'controls.png', action: ['click', 438, 421] }, // EXIT -> main
  { name: 'help-open', waitMs: 900, action: ['click', 396, 19] },                       // open HELP pull-down
  { name: 'help', waitMs: 900, shot: 'help.png', action: ['click', 318, 237] },         // Overview deck
  { name: 'overview', waitMs: 900, shot: 'overview.png', action: ['click', 438, 421] }, // EXIT -> main
  { name: 'weapons-open', waitMs: 900, action: ['click', 219, 461] },                   // WEAPONS CHART
  { name: 'weapons', waitMs: 900, shot: 'weapons.png', action: ['click', 438, 421] },   // EXIT -> main
  { name: 'scores-open', waitMs: 900, action: ['click', 425, 461] },                    // SCORE CHART
  { name: 'scores', waitMs: 900, shot: 'scores.png', action: ['click', 438, 421] },     // EXIT -> main
  { name: 'credits-open', waitMs: 900, action: ['click', 319, 19] },                    // CREDITS
  { name: 'credits', waitMs: 900, shot: 'credits.png', action: ['click', 438, 421] },   // EXIT -> main
  { name: 'quit-open', waitMs: 900, action: ['click', 473, 19] },                       // QUIT -> final card (3 s)
  { name: 'final', waitMs: 1200, shot: 'final.png' },
];

// Extra capture sets for the S3-a rows (UI-01/03/06/09/14/15). Step fields: atS = wait until N s after the first non-black frame,
// rec = 'start' | 'stop' (30 fps PNG sequence in <out>/rec/), key = xdotool key, ini = copy BH2002.ini to <out> as <name>.ini.
const FILE_CLICK = ['click', 165, 19];
export const EXTRA_SETS = {
  // UI-01: the four intro cards near the end of their hold. Card n is full at ready + 2.55 + (n * 2.55) + sum of earlier holds (1.5 2.5 2.0).
  intro: [
    { name: 'card1', atS: 3.3, shot: 'intro1.png' }, { name: 'card2', atS: 10.4, shot: 'intro2.png' },
    { name: 'card3', atS: 17.7, shot: 'intro3.png' }, { name: 'card4', atS: 25.0, shot: 'intro4.png' },
  ],
  // UI-01 (KG 80 f): the 2.5 s blank stage; `ready` is the first non-black frame, so a non-black shot before 2.5 s proves what the stage shows.
  introblank: [
    { name: 'b0', atS: 0.3, shot: 'blank0.png', allowBlack: true }, { name: 'b1', atS: 1.0, shot: 'blank1.png', allowBlack: true },
    { name: 'b2', atS: 1.8, shot: 'blank2.png', allowBlack: true }, { name: 'b3', atS: 2.6, shot: 'blank3.png', allowBlack: true },
  ],
  // UI-03 / UI-06: title -> main entrance and the FILE pull-down text fade, recorded; UI-09 save/load; UI-14 ini after setting changes.
  trans: [
    { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
    { name: 'title', waitMs: 2500, shot: 'title.png', ini: 'ini-before' },
    { name: 'rec-start', waitMs: 100, rec: 'start' },
    { name: 'load-game', waitMs: 300, action: ['click', 505, 448] },
    { name: 'rec-stop', waitMs: 4000, rec: 'stop', shot: 'pulldown.png' },
    { name: 'save-open', waitMs: 300, action: ['click', 320, 187] },
    { name: 'save', waitMs: 1800, shot: 'save.png', action: ['click', 438, 421] },
    { name: 'file2', waitMs: 2000, action: FILE_CLICK },
    { name: 'load-open', waitMs: 1500, action: ['click', 320, 213] },
    { name: 'load', waitMs: 1800, shot: 'load.png', action: ['click', 438, 421] },
    { name: 'opt', waitMs: 2000, action: ['click', 242, 19] },
    { name: 'audio-open', waitMs: 1500, action: ['click', 318, 237] },
    { name: 'music-off', waitMs: 900, action: ['click', 320, 198] },
    { name: 'sound-off', waitMs: 600, shot: 'audio-off.png', action: ['click', 320, 250] },
    { name: 'audio-exit', waitMs: 600, action: ['click', 438, 421] },
    { name: 'ini-mid', waitMs: 1500, ini: 'ini-mid', action: ['click', 473, 19] },   // QUIT -> final card, then exit
    { name: 'ini-after', waitMs: 6000, ini: 'ini-after' },
  ],
  // UI-15: NEW GAME from the FILE pull-down starts level 1; shots at 3 and 8 s after the click.
  play: [
    { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
    { name: 'title', waitMs: 2500, action: ['click', 505, 448] },
    { name: 'file', waitMs: 3000, action: ['click', 320, 266] },
    { name: 'new-3s', waitMs: 3000, shot: 'new-3s.png', allowBlack: true },
    { name: 'new-8s', waitMs: 5000, shot: 'new-8s.png', allowBlack: true },
    { name: 'new-14s', waitMs: 6000, shot: 'new-14s.png', allowBlack: true },
    { name: 'new-20s', waitMs: 6000, shot: 'new-20s.png', allowBlack: true },
  ],
};

// UI-15 (card U2): PLAY with progress. `titleplay` = fresh PLAY from the title; `level` = Load slot 1 (use --sav-level N), Esc out of the run,
// then PLAY / CONTINUE / NEW GAME on the post-game menu; `cp` copies a run file (BH2Game/BeachheadIn|Out) to <out>/<name>.txt after the wait.
const GAME_ESC = (n) => [
  { name: `${n}-run`, waitMs: 14000, shot: `${n}-14s.png`, allowBlack: true, cp: ['BH2Game/BeachheadIn', `${n}-in`] },
  { name: `${n}-run2`, waitMs: 8000, shot: `${n}-22s.png`, allowBlack: true, action: ['key', 'Escape'] },
  { name: `${n}-back`, waitMs: 14000, shot: `${n}-menu.png`, allowBlack: true, cp: ['BH2Game/BeachheadOut', `${n}-out`] },
];
EXTRA_SETS.titleplay = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, shot: 'title.png', action: ['click', 320, 448] },
  ...GAME_ESC('p1'),
];
EXTRA_SETS.level = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, action: ['click', 505, 448] },
  { name: 'file', waitMs: 3000, shot: 'file0.png', action: ['click', 320, 213] },
  { name: 'load', waitMs: 2000, shot: 'load.png', action: ['click', 200, 134] },
  { name: 'picked', waitMs: 800, shot: 'load-picked.png', action: ['click', 200, 421] },
  ...GAME_ESC('lo'),
  { name: 'play-click', waitMs: 500, shot: 'menu-after-lo.png', action: ['click', 322, 461] },
  ...GAME_ESC('pl'),
  { name: 'cont-click', waitMs: 500, shot: 'menu-after-pl.png', action: ['click', 320, 240] },
  ...GAME_ESC('co'),
  { name: 'new-click', waitMs: 500, shot: 'menu-after-co.png', action: ['click', 320, 266] },
  ...GAME_ESC('ne'),
  { name: 'last', waitMs: 500, shot: 'menu-after-ne.png' },
];

// UI-15 progress: PLAY level 1, `=` clears the enemy count (the original's own key), level 2 loads, Esc, then CONTINUE. won-out = end state + level reached,
// won-in = the level CONTINUE starts. Needs --timeout 200.
EXTRA_SETS.won = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, action: ['click', 320, 448] },
  { name: 'level1', waitFile: ['BH2Game/BeachheadIn', 60], waitMs: 12000, shot: 'level1.png', allowBlack: true, action: ['key', 'equal'] },
  { name: 'banner', waitMs: 2000, shot: 'banner.png', allowBlack: true },
  { name: 'level2', waitMs: 16000, shot: 'level2.png', allowBlack: true, action: ['key', 'Escape'] },
  { name: 'back', waitFile: ['BH2Game/BeachheadOut', 60], waitMs: 6000, shot: 'menu.png', cp: ['BH2Game/BeachheadOut', 'won-out'], action: ['click', 320, 240] },
  { name: 'cont', waitMs: 14000, shot: 'cont.png', allowBlack: true, cp: ['BH2Game/BeachheadIn', 'won-in'], action: ['key', 'Escape'] },
  { name: 'end', waitMs: 4000 },
];

// ui-more sets (credits / help decks / score-name entry). Click map: next arrow (559,241), icons MOUSE (200,58) KEY (438,58) JOY (200,421), EXIT (438,421).
const TO_MAIN = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, action: ['click', 505, 448] },   // LOAD GAME -> entrance + FILE pull-down
  { name: 'entr', waitMs: 2500, action: ['click', 242, 19] },     // OPTIONS pull-down (FILE is lit and cannot be clicked)
];
const NEXT = ['click', 559, 241];
const deck = (p, n, first) => Array.from({ length: n }, (_, i) => ({ name: `${p}${i + 1}`, waitMs: i ? 2500 : first, shot: `${p}${i + 1}.png`, action: NEXT }));
EXTRA_SETS.credits = [
  ...TO_MAIN,
  { name: 'open', waitMs: 900, action: ['click', 319, 19] },
  ...deck('credits', 7, 3000),
];
EXTRA_SETS.help = [
  ...TO_MAIN,
  { name: 'help-open', waitMs: 900, action: ['click', 396, 19] },
  { name: 'ctl-open', waitMs: 1500, action: ['click', 318, 211] },
  { name: 'mouse', waitMs: 3000, shot: 'ctl-mouse.png', action: ['click', 438, 58] },
  { name: 'key', waitMs: 2500, shot: 'ctl-key.png', action: ['click', 200, 421] },
  { name: 'joy', waitMs: 2500, shot: 'ctl-joy.png', action: ['click', 200, 58] },
  { name: 'mouse2', waitMs: 2500, shot: 'ctl-mouse2.png', action: ['click', 438, 421] },
  { name: 'ov-open', waitMs: 3000, shot: 'after-ctl-exit.png', action: ['click', 318, 237] },
  ...deck('ov', 6, 3000),
  { name: 'ov-exit', waitMs: 800, action: ['click', 438, 421] },
  { name: 'if-open', waitMs: 3000, shot: 'after-ov-exit.png', action: ['click', 318, 263] },
  { name: 'if1', waitMs: 3000, shot: 'if-interface.png', action: ['click', 438, 58] },
  { name: 'if2', waitMs: 2500, shot: 'if-game.png', action: ['click', 200, 58] },
  { name: 'if3', waitMs: 2500, shot: 'if-interface2.png' },
];
// UI-10 name entry: --seed-scores N sets all ten ini scores (copy only) so a level-1 death qualifies; PLAY from the title, no input, poll shots.
EXTRA_SETS.scorename = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, action: ['click', 320, 448] },
  { name: 'died', waitOut: 300, waitMs: 8000, shot: 'chart-edit.png', cp: ['BH2Game/BeachheadOut', 'out'] },   // waitOut = poll for BeachheadOut rewrite (the death), then waitMs
  { name: 'type', waitMs: 500, action: ['type', 'ACE'] },
  { name: 'typed', waitMs: 800, shot: 'chart-typed.png', action: ['key', 'Return'] },
  { name: 'entered', waitMs: 1500, shot: 'chart-entered.png' },
];

// R5a (RUL-06/11): level-1 Escape then the score chart. Run with --seed-scores 0. ~34 ticks/s (spec/game/camera-input.md), so t200 is ~5.9 s after level start.
EXTRA_SETS.scoreesc = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, action: ['click', 320, 448] },                    // PLAY
  { name: 'level', waitFile: ['BH2Game/BeachheadIn', 300], waitMs: 5900, action: ['key', 'Escape'] },
  { name: 'menu', waitFile: ['BH2Game/BeachheadOut', 300], waitMs: 2500, shot: 'menu.png', action: ['click', 425, 461] }, // SCORE CHART
  { name: 'chart', waitMs: 1500, shot: 'chart.png', ini: 'ini', cp: ['BH2Game/BeachheadOut', 'out'] },
];
// R5b tie (RUL-11, strict beat vs >=): scorename's first steps, then one death and a shot every 1.5 s for ~20 s after it (d00..d13).
EXTRA_SETS.scoretie = [
  ...EXTRA_SETS.scorename.slice(0, 2),
  { name: 'died', waitOut: 300, waitMs: 1000, shot: 'd00.png', cp: ['BH2Game/BeachheadOut', 'out'] },
  ...Array.from({ length: 13 }, (_, i) => ({ name: `d${i + 1}`, waitMs: 1500, shot: `d${String(i + 1).padStart(2, '0')}.png` })),
  { name: 'ini', waitMs: 300, ini: 'ini' },
];

// R13 (UI-02): title hover. Centres from SPEC-UI-082 rects (CREDITS 512,259 / HELP 100,416 / EXIT 0,416 hit 80x30 / LOAD 441,416, 128x64); PLAY and LOAD as used elsewhere.
const TITLE_BTNS = [['credits', 576, 291], ['exit', 40, 431], ['help', 164, 448], ['play', 320, 448], ['load', 505, 448]];
EXTRA_SETS.titlehover = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, shot: 'title-base.png' },
  { name: 'm-off', waitMs: 600, action: ['move', 320, 100] },   // baseline: mouse off all buttons
  { name: 'title-off', waitMs: 300, shot: 'title-off.png' },
  ...TITLE_BTNS.flatMap(([n, x, y]) => [
    { name: `m-${n}`, waitMs: 600, action: ['move', x, y] },
    { name: `hover-${n}`, waitMs: 300, shot: `hover-${n}.png` },
  ]),
];

// K23 (UI-13): WEAPONS CHART is a main-bar button (SPEC-UI-060, x155 w128 y448), so the title must reach the main bar first:
// LOAD GAME -> entrance. (219,461) on the bare title would hit HELP (SPEC-UI-082 rect 100..228 x 416..480). Grid cells per the K23 card.
const WEAP_OPEN = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, action: ['click', 505, 448] },
  { name: 'weapons-open', waitMs: 2500, action: ['click', 219, 461] },
];
const WEAP_CELLS = [197, 320, 443].flatMap((x) => [134, 239, 345].map((y) => [x, y]));
EXTRA_SETS.weapdata = [
  ...WEAP_OPEN,
  ...WEAP_CELLS.flatMap(([x, y], i) => [
    { name: `c${i + 1}-open`, waitMs: 900, action: ['click', x, y] },
    { name: `c${i + 1}`, waitMs: 2500, shot: `cell${i + 1}.png`, action: ['click', 438, 421] },   // EXIT
    { name: `c${i + 1}-back`, waitMs: 900, shot: `cell${i + 1}-back.png` },
  ]),
];

// Hover art in the menus (UI-04, UI-09, UI-11, UI-13): pull-down row, vehicle cell, corner labels, save slot.
const HOV = (n, x, y) => [{ name: `m-${n}`, waitMs: 600, action: ['move', x, y] }, { name: n, waitMs: 400, shot: `${n}.png` }];
EXTRA_SETS.menuhover = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, action: ['click', 505, 448] },
  { name: 'file', waitMs: 2500, action: ['move', 40, 300] },
  ...HOV('row', 318, 211),
  { name: 'save-open', waitMs: 300, action: ['click', 318, 185] },
  { name: 'save-wait', waitMs: 2000, action: ['move', 40, 300] },
  ...HOV('slot', 220, 175), ...HOV('label-save', 200, 421), ...HOV('label-cancel', 438, 421),
  { name: 'save-exit', waitMs: 300, action: ['click', 438, 421] },
  { name: 'weapons-open', waitMs: 2500, action: ['click', 219, 461] },
  { name: 'weapons-wait', waitMs: 2000, action: ['move', 40, 300] },
  ...HOV('cell', 320, 239), ...HOV('label-exit', 438, 421),
  { name: 'weapons-exit', waitMs: 300, action: ['click', 438, 421] },
  { name: 'help-open', waitMs: 2500, action: ['click', 396, 19] },
  { name: 'ctl-open', waitMs: 900, action: ['click', 318, 211] },
  { name: 'ctl-wait', waitMs: 2000, action: ['move', 40, 300] },
  ...HOV('label-mouse', 200, 58), ...HOV('label-key', 438, 58), ...HOV('label-joy', 200, 421),
];

// Save slot picked and edited (UI-09), hover on the option rows (UI-12) and on a data page arrow (UI-13).
const OPT = (n, y, hy) => [{ name: `${n}-menu`, waitMs: 1500, action: ['click', 242, 19] }, { name: `${n}-open`, waitMs: 900, action: ['click', 318, y] },
  { name: `${n}-wait`, waitMs: 2000, action: ['move', 40, 300] }, ...HOV(`opt-${n}`, 318, hy), { name: `${n}-exit`, waitMs: 300, action: ['click', 438, 421] }];
EXTRA_SETS.menupick = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title', waitMs: 2500, action: ['click', 505, 448] },
  { name: 'save-open', waitMs: 2500, action: ['click', 318, 185] },
  { name: 'pick', waitMs: 2000, action: ['click', 220, 134] },
  { name: 'pick-off', waitMs: 600, action: ['move', 40, 300] },
  ...[1, 2, 3, 4].map((i) => ({ name: `picked-${i}`, waitMs: 170, shot: `picked-${i}.png` })),
  { name: 'bs', waitMs: 300, action: ['key', 'BackSpace'] },
  ...[1, 2, 3, 4].map((i) => ({ name: `edited-${i}`, waitMs: 370, shot: `edited-${i}.png` })),
  { name: 'save-exit', waitMs: 300, action: ['click', 438, 421] },
  ...OPT('video', 211, 212), ...OPT('audio', 237, 212), ...OPT('controls', 263, 212),
  { name: 'weapons-open', waitMs: 2500, action: ['click', 219, 461] },
  { name: 'cell-open', waitMs: 2000, action: ['click', 197, 134] },
  { name: 'cell-wait', waitMs: 2500, action: ['move', 40, 300] },
  ...HOV('arrow-next', 560, 240),
];

// What the main screen and the save list show after leaving a page (UI-04, UI-05, UI-09, UI-13), by real clicks.
const EXIT_CLICK = ['click', 438, 421], OFF = ['move', 40, 300];
const BACK = (n) => [{ name: `${n}-exit`, waitMs: 2500, action: EXIT_CLICK }, { name: `${n}-off`, waitMs: 200, action: OFF }, { name: n, waitMs: 4500, shot: `${n}.png` }];
EXTRA_SETS.menuback = [
  { name: 'intro-skip', waitMs: 3500, action: ['click', 320, 240] },
  { name: 'title-help', waitMs: 2500, action: ['click', 164, 448] },
  { name: 'help-off', waitMs: 300, action: OFF },
  { name: 'help', waitMs: 4500, shot: 'title-help.png' },
  { name: 'empty-click', waitMs: 100, action: ['click', 320, 400] },
  { name: 'empty', waitMs: 900, shot: 'empty-click.png' },
  { name: 'options', waitMs: 300, action: ['click', 242, 19] },
  { name: 'video', waitMs: 900, action: ['click', 318, 211] }, ...BACK('after-video'),
  { name: 'weapons', waitMs: 300, action: ['click', 219, 461] },
  { name: 'cell', waitMs: 2500, action: ['click', 197, 134] }, ...BACK('after-data'), ...BACK('after-grid'),
  { name: 'options2', waitMs: 300, action: ['click', 242, 19] },
  { name: 'video2', waitMs: 900, action: ['click', 318, 211] },
  { name: 'bar-credits', waitMs: 2500, action: ['click', 319, 19] },
  { name: 'credits-off', waitMs: 200, action: OFF },
  { name: 'credits', waitMs: 3500, shot: 'bar-credits.png' }, ...BACK('after-credits'),
  { name: 'save', waitMs: 300, action: ['click', 318, 185] },
  { name: 'pick', waitMs: 2500, action: ['click', 220, 155] },
  { name: 'type', waitMs: 600, action: ['type', 'ab.c'] },
  { name: 'typed-off', waitMs: 600, action: OFF },
  { name: 'typed', waitMs: 600, shot: 'typed.png' },
  { name: 'save-click', waitMs: 300, action: ['click', 200, 421] },
  { name: 'saved-off', waitMs: 600, action: OFF },
  { name: 'saved', waitMs: 600, shot: 'saved.png' }, ...BACK('after-save'),
  { name: 'load', waitMs: 300, action: ['click', 318, 211] },
  { name: 'load-off', waitMs: 200, action: OFF },
  { name: 'load-kept', waitMs: 2500, shot: 'load-kept.png' },
  { name: 'pick-empty', waitMs: 300, action: ['click', 220, 260] },
  { name: 'load-click', waitMs: 600, action: ['click', 200, 421] },
  { name: 'started', waitMs: 9000, shot: 'load-empty.png', allowBlack: true, cp: ['BH2Game/BeachheadIn', 'load-empty-in'] },
];

// First data page (cell 1), then one shot before each candidate tab / arrow click.
EXTRA_SETS.weapprobe = [
  ...WEAP_OPEN,
  { name: 'open-cell', waitMs: 2500, action: ['click', 197, 134] },
  ...[['tab-mouse', 200, 58], ['tab-hdr', 438, 58], ['tab-joy', 200, 421], ['arrow-prev', 64, 225], ['arrow-next', 543, 225]]
    .map(([n, x, y]) => ({ name: n, waitMs: 1500, shot: `probe-${n}.png`, action: ['click', x, y] })),
  { name: 'probe-end', waitMs: 1500, shot: 'probe-end.png' },
];

// Data page arrows (next 560,240 / prev 80,240) and a coarse hover grid over the top bar (move, then shot; hover frames only).
EXTRA_SETS.weapprobe2 = [
  ...WEAP_OPEN,
  { name: 'open-cell', waitMs: 2500, action: ['click', 197, 134] },
  { name: 'cell1', waitMs: 1500, shot: 'cell1.png' },
  { name: 'next', waitMs: 1500, action: ['click', 560, 240] },
  { name: 'after-next', waitMs: 1500, shot: 'after-next.png' },
  { name: 'prev', waitMs: 1500, action: ['click', 80, 240] },
  { name: 'after-prev', waitMs: 1500, shot: 'after-prev.png' },   // plain page reference for the grid
  ...[20, 60, 100].flatMap((y) => Array.from({ length: 15 }, (_, i) => 40 + i * 40).flatMap((x) => [
    { name: `mv-${y}-${x}`, waitMs: 300, action: ['move', x, y] },
    { name: `g-${y}-${x}`, waitMs: 300, shot: `g-${y}-${x}.png` },
  ])),
];

// Shape check for one step (coordinates are not checked). Returns a problem string or null.
const ACTION_ARGS = { click: 2, move: 2, key: 1, type: 1 };
export function stepProblem(st) {
  if (typeof st.name !== 'string') return 'name';
  if (typeof st.waitMs !== 'number' && typeof st.atS !== 'number') return 'needs waitMs or atS';
  if (st.waitFile !== undefined && !(Array.isArray(st.waitFile) && typeof st.waitFile[0] === 'string' && st.waitFile[1] > 0)) return 'waitFile must be [relPath, seconds]';
  if (st.waitOut !== undefined && !(st.waitOut > 0)) return 'waitOut must be seconds';
  if (st.shot !== undefined && !/\.png$/.test(st.shot)) return 'shot must be .png';
  if (st.action !== undefined && !(Array.isArray(st.action) && ACTION_ARGS[st.action[0]] === st.action.length - 1)) return 'bad action';
  if (st.cp !== undefined && !(Array.isArray(st.cp) && st.cp.length === 2)) return 'cp must be [src, name]';
  if (st.ini !== undefined && typeof st.ini !== 'string') return 'ini must be a name';
  if (st.rec !== undefined && !['start', 'stop'].includes(st.rec)) return 'rec must be start or stop';
  return null;
}

// Game-copy file and timeout (seconds) a step waits for: waitFile, or the legacy waitOut (BeachheadOut).
export function waitTarget(st) {
  if (st.waitFile) return st.waitFile;
  if (st.waitOut) return ['BH2Game/BeachheadOut', st.waitOut];
  return null;
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function main() {
  const argv = process.argv.slice(2);
  const opt = (n, d) => { const i = argv.indexOf(`--${n}`); return i >= 0 ? argv[i + 1] : d; };
  const outDir = path.resolve(root, opt('out', 'out/ref/menu-shots'));
  const timeoutS = Number(opt('timeout', '120'));
  const setName = opt('set', null);
  const STEPS = setName ? EXTRA_SETS[setName] : MENU_STEPS;
  if (!STEPS) throw new Error(`unknown --set ${setName}`);
  for (const st of STEPS) { const p = stepProblem(st); if (p) throw new Error(`bad step ${st.name}: ${p}`); }
  if (!outDir.startsWith(`${root}/out/`)) throw new Error('--out must stay under out/');
  if (!(timeoutS > 0)) throw new Error(`bad --timeout: ${timeoutS}`);

  const origDir = `${root}/out/wine/game`;
  if (!existsSync(`${origDir}/BH2002.exe`)) throw new Error('missing out/wine/game/BH2002.exe (run wine-setup.mjs)');
  const copyDir = `${root}/out/trace/menu-copy`;
  rmSync(copyDir, { recursive: true, force: true });
  mkdirSync(path.dirname(copyDir), { recursive: true });
  cpSync(origDir, copyDir, { recursive: true });
  rmSync(`${copyDir}/BeachheadIn`, { force: true });
  const savLevel = opt('sav-level', null);
  if (savLevel !== null) {   // slot 1 .sav, SPEC-UI-084 layout: name[30] level[10] width[10] MouseMode[2] MouseInvert[2]
    const b = Buffer.alloc(54); b.write('AAAA'); b.write(String(Number(savLevel)), 30); b.write('800', 40); b.write('0', 50); b.write('1', 52);
    writeFileSync(`${copyDir}/Save/00000001.sav`, b);
  }
  const seed = opt('seed-scores', null);
  if (seed !== null) {   // copy only: all ten scores = N
    const f = `${copyDir}/BH2002.ini`;
    writeFileSync(f, readFileSync(f, 'utf8').replace(/^(Score\d+)=.*$/gm, `$1=${Number(seed)}`));
  }
  mkdirSync(outDir, { recursive: true });

  const useNix = !has('wine');
  const NIX = ['develop', '--offline', '-c', 'env'];
  const prefix = `${root}/out/wine/prefix`;
  const xdo = spawnSync(useNix ? 'nix' : 'which', useNix ? ['develop', '--offline', '-c', 'which', 'xdotool'] : ['xdotool'], { encoding: 'utf8' }).stdout.trim().split('\n').pop();
  if (!xdo || !xdo.startsWith('/')) throw new Error('xdotool not found');

  let n = 90; while (existsSync(`/tmp/.X11-unix/X${n}`)) n++;
  const D = `:${n}`;
  const log = openSync(`${outDir}/run.log`, 'w');
  const kids = [];
  const killWine = () => {
    const [kc, ka] = useNix ? ['nix', [...NIX, `WINEPREFIX=${prefix}`, 'wineserver', '-k']] : ['wineserver', ['-k']];
    spawnSync(kc, ka, { stdio: 'ignore' });
  };
  const cleanup = () => {
    for (const p of kids) try { process.kill(-p.pid, 'SIGTERM'); } catch {}
    killWine();
  };
  process.once('SIGINT', () => { cleanup(); process.exit(130); });
  process.once('SIGTERM', () => { cleanup(); process.exit(143); });
  process.once('exit', cleanup);

  try {
    const xvfb = spawn('nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', 'LIBGL_DRIVERS_PATH=/usr/lib64/dri', 'LIBGL_ALWAYS_SOFTWARE=1',
      'Xvfb', D, '-screen', '0', '640x480x24', '-nolisten', 'tcp', '+extension', 'GLX', '+iglx'], { detached: true, stdio: ['ignore', log, log] });
    kids.push(xvfb);
    for (let i = 0; i < 100 && !existsSync(`/tmp/.X11-unix/X${n}`); i++) await sleep(100);
    if (!existsSync(`/tmp/.X11-unix/X${n}`)) throw new Error('Xvfb did not start');

    const env = { ...process.env, WINEPREFIX: prefix, WINEDEBUG: '-all', ...SOFT_GPU, DISPLAY: D };
    delete env.WAYLAND_DISPLAY;
    // Kill any stale wineserver for this prefix so Wine binds to our new Xvfb display (as video.mjs does).
    killWine();

    const kv = [`WINEPREFIX=${prefix}`, 'WINEDEBUG=-all', `DISPLAY=${D}`, ...Object.entries(SOFT_GPU).map(([k, v]) => `${k}=${v}`)];
    const [c, a] = useNix ? ['nix', [...NIX, 'LD_LIBRARY_PATH=/usr/lib64', ...kv, 'wine', 'BH2002.exe']] : ['wine', ['BH2002.exe']];
    const game = spawn(c, a, { cwd: copyDir, env, detached: true, stdio: ['ignore', log, log] });
    kids.push(game);

    const xd = (args) => spawnSync(xdo, args, { env, encoding: 'utf8' });
    const grab = (outPng) => {
      const r = spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-video_size', '640x480', '-i', D, '-frames:v', '1', outPng], { stdio: 'inherit' });
      if (r.status !== 0) throw new Error(`ffmpeg grab failed for ${path.basename(outPng)}`);
    };
    const deadline = Date.now() + timeoutS * 1000;
    const probePng = path.join(outDir, 'probe.png');
    try {
      for (let ready = false; !ready;) {
        if (game.exitCode !== null) throw new Error(`BH2002.exe exited (${game.exitCode}) before drawing`);
        if (Date.now() > deadline) throw new Error('BH2002.exe never drew a non-black frame');
        await sleep(500);
        grab(probePng);
        const s = inspectPng(readFileSync(probePng));
        if (!s.uniform && s.mean1000 > 1.5) ready = true;
      }
    } finally {
      rmSync(probePng, { force: true });
    }
    const wins = xd(['search', '--onlyvisible', '--name', '.']).stdout.trim().split('\n').filter(Boolean);
    if (wins.length) xd(['windowfocus', wins.at(-1)]);
    writeSync(log, `getwindowfocus: ${xd(['getwindowfocus']).stdout.trim()}\n`);

    const readyAt = Date.now();
    let recProc = null;
    for (const step of STEPS) {
      if (Date.now() > deadline) throw new Error('timeout during menu capture');
      const wt = waitTarget(step);
      if (wt) {
        const f = `${copyDir}/${wt[0]}`;
        while (Date.now() < readyAt + wt[1] * 1000 && !(existsSync(f) && statSync(f).mtimeMs > readyAt)) await sleep(500);
        if (!(existsSync(f) && statSync(f).mtimeMs > readyAt)) throw new Error(`step ${step.name}: ${wt[0]} not rewritten within ${wt[1]} s`);
      }
      if (step.atS !== undefined) await sleep(Math.max(0, readyAt + step.atS * 1000 - Date.now()));
      else await sleep(step.waitMs);
      if (step.ini) spawnSync('cp', ['-f', `${copyDir}/BH2002.ini`, path.join(outDir, `${step.ini}.ini`)]);
      if (step.cp) spawnSync('cp', ['-f', `${copyDir}/${step.cp[0]}`, path.join(outDir, `${step.cp[1]}.txt`)]);
      if (step.rec === 'start') {
        mkdirSync(`${outDir}/rec`, { recursive: true });
        recProc = spawn('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-framerate', '30', '-video_size', '640x480', '-i', D, `${outDir}/rec/f%03d.png`], { stdio: 'ignore' });
      }
      if (step.rec === 'stop' && recProc) { recProc.kill('SIGINT'); await sleep(500); recProc = null; }
      if (step.shot) {
        const outPng = path.join(outDir, step.shot);
        grab(outPng);
        try { if (!step.allowBlack) assertCapturedPngValid(outPng, step.shot); } catch (e) { writeSync(log, `${e.message}\n`); throw e; }
      }
      if (step.action) {
        if (step.action[0] === 'type') xd(['type', '--delay', '150', step.action[1]]);
        else if (step.action[0] === 'key') xd(['key', step.action[1]]);
        else if (step.action[0] === 'move') xd(['mousemove', String(step.action[1]), String(step.action[2])]);   // hover only, no button
        else if (step.action[0] === 'click') {
          xd(['mousemove', String(step.action[1]), String(step.action[2])]);
          await sleep(100);
          xd(['mousedown', '1']);
          await sleep(50);
          xd(['mouseup', '1']);
        }
      }
    }
    await sleep(3000);
  } finally {
    cleanup();
  }
  console.log(`wrote menu screenshots in ${outDir}`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  main().catch((e) => { console.error(`menu-shots.mjs: ${e.message}`); process.exit(1); });
}
