#!/usr/bin/env node
// Scripted play of the ORIGINAL game with no human: starts video.mjs (private Xvfb display + recording), then injects mouse and
// keys through XTEST (xdotool, from flake.nix) into that display, logging every action into the recording's events.log (ms since
// recording start, same clock as frames.tsv).
//   node tools/wine-ref/play.mjs SCENARIO [N | --level N] [--width 800] [--fps 60]     (scenarios: node tools/wine-ref/play.mjs list)
// BH2.exe starts the level straight from BeachheadIn (video.mjs writes it), so there is no launcher or menu to click.
// Controls (spec/game/camera-input.md): yaw is a RATE from the mouse offset to the fixed point (320,240) (tight mode: dx*0.02 deg
// per tick, ~34.5 ticks/s => 0.69 deg/s per pixel); pitch is a DELTA of the vertical offset (0.2 deg per pixel, up = mouse up).
// Left button fires; Space next weapon, M missile, F flare, B bombers, G pistol, 1 unlimited ammo, 2 unlimited shield, Esc leave.
import { spawn, spawnSync } from 'node:child_process';
import { appendFileSync, existsSync, readFileSync, rmSync, writeFileSync, openSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const ref = `${root}/out/ref`;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const NX = 320, NY = 240; // neutral point of the game's mouse reading (original, SPEC-GAME-040)

// Scenario steps: [verb, ...args]. Verbs: wait ms | mark text | key name | fire ms | hold ms (button down, no release) | release |
// turn dx ms (hold yaw rate dx px, then stop) | pitch deg (absolute from level start, + = up) | sweep dx ms (turn while keeping fire held)
// | burst n fireMs gapMs | rep n [steps...]
const burst = (n, fire, gap) => ['rep', n, ['fire', fire], ['wait', gap]];
const SCEN = {
  // (a) night level with Spotlight, APC + CH53 + cobra + flares (Level_23)
  night: { level: 23, steps: [['key', '2'], ['mark', 'cheat-shield-on'], ['wait', 4000], ['key', 'f'], ['wait', 1500], ['key', 'f'], ['wait', 4000],
    ['rep', 6, ['turn', 90, 5000], ['wait', 300]]] },
  // (b) tank-heavy level (Level_10: 6 tanks + APCs)
  tanks: { level: 10, steps: [['key', '2'], ['rep', 8, ['sweep', 60, 6000], ['wait', 300]]] },
  // (c) sustained bursts of each weapon: gun, then Space cycles (cannon, pistol ...), M missile
  weapons: { level: 1, steps: [['key', '1'], ['key', '2'], ['wait', 1000], ['pitch', -6], ['wait', 800], ['mark', 'gun-burst'], ['fire', 6000], ['wait', 1500],
    ['key', 'space'], ['wait', 600], ['mark', 'weapon2-burst'], ['fire', 6000], ['wait', 1500], ['key', 'space'], ['wait', 600], ['mark', 'weapon3-burst'], ['fire', 6000], ['wait', 1500],
    ['key', 'space'], ['wait', 600], ['mark', 'weapon4-burst'], ['fire', 6000], ['wait', 1500], ['key', 'g'], ['wait', 600], ['mark', 'pistol-burst'], ['fire', 6000], ['wait', 1500],
    ['key', 'm'], ['wait', 600], ['mark', 'missile'], ['fire', 4000], ['wait', 3000]] },
  // (d1) Esc during play; (d2) Esc during the GAME OVER countdown (no cheats: stand still until the shield runs out)
  'esc-play': { level: 3, steps: [['wait', 6000], ['mark', 'esc-pressed'], ['key', 'Escape'], ['wait', 5000]] },
  'esc-gameover': { level: 10, steps: [['waitbanner', 420000], ['wait', 1500], ['mark', 'esc-pressed'], ['key', 'Escape'], ['wait', 6000]] },
  // (e) APC / CH53 close watch: aim at the sector and hold fire (Level_23 has both; Level_11 has CH53 only)
  apc: { level: 4, steps: [['key', '2'], ['key', '1'], ['rep', 16, ['turn', 45, 6000], ['wait', 200]]] },
  ch53: { level: 11, steps: [['key', '2'], ['key', '1'], ['rep', 10, ['turn', 45, 6000], ['wait', 200]]] },
  // (f) soldiers close-up (level with APC + cobra), standing still, shield cheat on
  // (h) squad close-up: level 4 (APCs), camera fixed, shield cheat on, 3 minutes standing still: settled soldiers, strafes, grenades
  squad: { level: 4, steps: [['key', '2'], ['wait', 180000]] },
  soldiers: { level: 6, steps: [['key', '2'], ['wait', 90000]] },
  // (g) jets and flares (Level_5 has 4 jets; Level_24 night has 9 jets and Spotlight)
  jets: { level: 5, steps: [['key', '2'], ['key', '1'], ['rep', 8, ['turn', 70, 5000], ['wait', 200]]] },
  jets24: { level: 24, steps: [['key', '2'], ['key', '1'], ['rep', 3, ['key', 'f'], ['wait', 1200]], ['rep', 8, ['turn', 70, 5000], ['wait', 200]]] },
};
if (process.argv[2] === 'list' || !SCEN[process.argv[2]]) { console.log('scenarios:', Object.keys(SCEN).join(' ')); process.exit(process.argv[2] === 'list' ? 0 : 2); }
const name = process.argv[2], argv = process.argv.slice(3);
const opt = (n, d) => { const i = argv.indexOf(`--${n}`); return i < 0 ? d : argv[i + 1]; };
const sc = { ...SCEN[name] }, width = opt('width', '800');
sc.level = opt('level', /^\d+$/.test(argv[0] ?? '') ? argv[0] : sc.level); // `SCENARIO 7` or `SCENARIO --level 7` overrides the scenario's level
if (!/^\d+$/.test(String(sc.level)) || Number(sc.level) < 1) { console.error('bad level:', sc.level); process.exit(2); }

// xdotool: the absolute store path, resolved once (a `nix develop` per call would cost seconds)
const xdo = spawnSync('nix', ['develop', '--offline', root, '-c', 'which', 'xdotool'], { encoding: 'utf8' }).stdout.trim().split('\n').pop();
if (!xdo.startsWith('/')) { console.error('xdotool missing: add pkgs.xdotool to flake.nix (project-local)'); process.exit(1); }

const t0 = Date.now() - 2000;
rmSync(`${ref}/CURRENT`, { force: true });
const logf = openSync(`${ref}/play-${name}.log`, 'w');
const vid = spawn('node', [`${root}/tools/wine-ref/video.mjs`, 'original', '--level', String(sc.level), '--width', width, '--fps', opt('fps', '60'), '--max', '1500'], { stdio: ['ignore', logf, logf], detached: true });
const vdone = new Promise((r) => vid.on('exit', r));
let dir = null, D = null, rec0 = null;
const evs = () => (dir && existsSync(`${dir}/events.log`) ? readFileSync(`${dir}/events.log`, 'utf8') : '');
for (let i = 0; i < 6000 && rec0 === null; i++) {
  await sleep(200);
  if (vid.exitCode !== null) { console.error('video.mjs exited early, see', `${ref}/play-${name}.log`); process.exit(1); }
  if (!dir) dir = spawnSync('sh', ['-c', `ls -dt ${ref}/vid-* | head -1`], { encoding: 'utf8' }).stdout.trim() || null;
  if (dir && Date.parse(dir.match(/vid-(.*)$/)[1].replace(/T(\d+)-(\d+)-(\d+)-(\d+)Z/, 'T$1:$2:$3.$4Z')) < t0) dir = null; // a dir from an earlier run
  const e = evs(), m = e.match(/xvfb\t(:\d+)/);
  if (m && !D) { D = m[1]; xd(['mousemove', NX, NY]); } // centre the pointer before the game reads it
  if (D && existsSync(`${ref}/CURRENT`) && /record-start/.test(e)) rec0 = Number(readFileSync(`${ref}/CURRENT`, 'utf8').split('\n')[1]);
}
function xd(a) { return spawnSync(xdo, a, { env: { ...process.env, DISPLAY: D }, encoding: 'utf8' }); }
const mark = (t) => appendFileSync(`${dir}/events.log`, `${Date.now() - rec0}\tplay\t${t}\n`);
console.log(`display ${D} dir ${dir}`);
xd(['mousemove', NX, NY]);
mark(`scenario ${name} level ${sc.level}`);
// the window needs X focus for keys (no window manager in Xvfb)
{ const w = xd(['search', '--onlyvisible', '--name', '.']).stdout.trim().split('\n').filter(Boolean); xd(['windowfocus', w.at(-1) ?? '']); mark(`focus windows=${w.length}`); }

let y = NY; // current mouse Y (pitch is the integral of its change)
const toY = (ny) => { y = Math.max(0, Math.min(479, ny)); xd(['mousemove', NX, y]); };
async function run(steps) {
  for (const [v, a, b, ...r] of steps) {
    if (v === 'wait') await sleep(a);
    else if (v === 'mark') mark(a);
    else if (v === 'waitbanner') { // GAME OVER = black rounded box in the screen centre (spec/analysis/game-over-flow-rec1.md): poll until the centre goes dark
      const [W, H] = [Number(width), Number(width) * 3 / 4], g = `${ref}/play-probe.png`;
      for (const t0 = Date.now(); Date.now() - t0 < a; await sleep(300)) {
        spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-f', 'x11grab', '-video_size', `${W}x${H}`, '-i', D, '-frames:v', '1', '-vf', `crop=240:40:${W / 2 - 120}:${H / 2 - 20}`, g]);
        if (Number(spawnSync('magick', [g, '-colorspace', 'Gray', '-threshold', '12%', '-format', '%[fx:mean]', 'info:'], { encoding: 'utf8' }).stdout) < 0.08) { mark('game-over-detected'); break; }
      }
    }
    else if (v === 'key') { mark(`key ${a}`); xd(['key', a]); }
    else if (v === 'fire') { mark(`fire-down ${a}ms`); xd(['mousedown', '1']); await sleep(a); xd(['mouseup', '1']); mark('fire-up'); }
    else if (v === 'hold') { mark('fire-down'); xd(['mousedown', '1']); await sleep(a || 0); }
    else if (v === 'release') { xd(['mouseup', '1']); mark('fire-up'); }
    else if (v === 'turn' || v === 'sweep') {
      mark(`${v} dx=${a} ${b}ms`); if (v === 'sweep') xd(['mousedown', '1']);
      xd(['mousemove', NX + a, y]); await sleep(b); xd(['mousemove', NX, y]);
      if (v === 'sweep') xd(['mouseup', '1']); mark(`${v}-end`);
    } else if (v === 'pitch') { mark(`pitch ${a}`); toY(NY - a / 0.2); }
    else if (v === 'rep') for (let i = 0; i < a; i++) await run([b, ...r]);
  }
}
await run(sc.steps);
mark('scenario-end');
await sleep(1500);
writeFileSync(`${ref}/STOP`, '');
await vdone;
console.log(readFileSync(`${ref}/play-${name}.log`, 'utf8').trim().split('\n').pop(), '\nevents:', `${dir}/events.log`);
