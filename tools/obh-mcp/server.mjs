#!/usr/bin/env node
// MCP bridge to the game's control channel (SPEC-DEBUG-043..046). Node built-ins only; MCP JSON-RPC over stdio, logs on stderr.
// Register (per user, never committed), from the repo root:  claude mcp add -s local obh -- node tools/obh-mcp/server.mjs
import net from 'node:net';
import fs from 'node:fs';
import path from 'node:path';
import readline from 'node:readline';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const SOCK = process.env.OBH_SOCK || `${root}/out/ctl/obh.sock`;
const log = (...a) => console.error('obh-mcp:', ...a);

// ---- connection to the game ----
let conn = null, child = null, nextId = 1, buf = '';
const waiting = new Map();
function onData(d) {
  buf += d;
  for (let i; (i = buf.indexOf('\n')) >= 0;) {
    const line = buf.slice(0, i); buf = buf.slice(i + 1);
    let m; try { m = JSON.parse(line); } catch { log('bad reply', line.slice(0, 80)); continue; }
    const w = waiting.get(m.id); if (w) { waiting.delete(m.id); clearTimeout(w.t); w.res(m); } else if (m.error === 'busy') log('game is busy: another client is attached');
  }
}
function connect(p = SOCK) {
  return new Promise((res, rej) => {
    const s = net.connect(p);
    s.once('connect', () => { s.on('data', onData); s.on('close', () => { if (conn === s) conn = null; for (const w of waiting.values()) { clearTimeout(w.t); w.rej(new Error('connection closed')); } waiting.clear(); }); s.on('error', () => {}); conn = s; buf = ''; res(); });
    s.once('error', rej);
  });
}
function call(cmd, args = {}, timeout = cmd === 'step' ? 120000 : 30000) {
  if (!conn) return Promise.reject(new Error('not running, call obh_launch'));
  const id = nextId++;
  return new Promise((res, rej) => {
    const t = setTimeout(() => { waiting.delete(id); rej(new Error(`no reply to ${cmd} in ${timeout / 1000}s (connection kept)`)); }, timeout);
    waiting.set(id, { res, rej, t });
    conn.write(JSON.stringify({ id, cmd, ...args }) + '\n');
  });
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function attach(p) { await connect(p); const h = await call('hello'); if (!h.ok) throw new Error(h.error); return h; }

async function launch({ level = 1, seed, hidden = false, ui = false } = {}) {
  if (conn) { try { const h = await call('hello'); if (h.ok) return h; } catch {} }
  try { return await attach(); } catch {}                      // already running: attach
  const args = [`${root}/scripts/run.mjs`, '--control', '--level', String(level), ...(seed !== undefined ? ['--seed', String(seed)] : []), ...(hidden ? ['--hidden'] : []), ...(ui ? ['--ui'] : [])];
  fs.mkdirSync(`${root}/out/ctl`, { recursive: true });
  const logFd = fs.openSync(`${root}/out/ctl/game.log`, 'w');
  child = spawn(process.execPath, args, { cwd: root, stdio: ['ignore', logFd, logFd], detached: true });   // own process group: run.mjs waits on the game, so kill the group
  let exited = false; child.once('exit', (c) => { exited = true; child = null; log('game exited', c); });
  for (let i = 0; i < 300 && !exited; i++) { await sleep(200); try { return await attach(); } catch {} }
  throw new Error(exited ? 'the game exited while starting (see out/ctl/game.log)' : 'no control socket after 60 s (see out/ctl/game.log)');
}

function runTest({ target = 'tests/play' } = {}) {
  const abs = path.resolve(root, target);
  if (path.relative(`${root}/tests/play`, abs).startsWith('..')) throw new Error('target must be under tests/play/');
  return new Promise((res) => {
    let out = '';
    const p = spawn(process.execPath, ['--test', '--test-concurrency=1', abs], { cwd: root });
    p.stdout.on('data', (d) => { out += d; }); p.stderr.on('data', (d) => { out += d; });
    p.on('exit', (code) => res({ ok: code === 0, exit: code, output: out.slice(-8000) }));
  });
}

// ---- tools: one table (SPEC-DEBUG-044) ----
const S = (type, description, extra = {}) => ({ type, description, ...extra });
const TOOLS = {
  obh_launch: { d: 'Start the game with the control channel (or attach if it already runs). Starts in play at `level` unless `ui`.', p: { level: S('integer', '1..99, default 1'), seed: S('integer', 'level RNG seed (uint32)'), hidden: S('boolean', 'hidden window (800x600 surface)'), ui: S('boolean', 'start in the front-end instead of play') }, run: launch },
  obh_attach: { d: 'Attach to a running game (default socket out/ctl/obh.sock).', p: { path: S('string', 'socket path') }, run: (a) => attach(a.path) },
  obh_hello: { d: 'Game version, tick, screen, level, seed and command list.', cmd: 'hello' },
  obh_pause: { d: 'Pause (on: true) or resume the wall-clock simulation; paused, the sim advances only through obh_step.', p: { on: S('boolean', 'default true') }, cmd: 'pause' },
  obh_step: { d: 'Run exactly n sim ticks (play) or n front-end frames (menu) with the current injected input, then render one frame.', p: { n: S('integer', '1..100000, default 1') }, cmd: 'step' },
  obh_seed: { d: 'Restart the current level with this seed.', p: { value: S('integer', 'uint32') }, req: ['value'], cmd: 'seed' },
  obh_level: { d: 'Start level n from any screen.', p: { n: S('integer', '-1 (empty debug room) or 1..99'), seed: S('integer', 'optional uint32') }, req: ['n'], cmd: 'level' },
  obh_input: { d: 'Inject game input: game.{fire,next_weapon,missile,flare,bomber,pistol,loose_toggle,invert,sound_toggle,cheat_ammo,cheat_shield,pause,clear_enemy,quit} booleans plus aim_x (-320..319), aim_y (-240..239); `ticks` = how long fire is held.', p: { game: S('object', 'fields as listed'), ticks: S('integer', 'default 1') }, req: ['game'], cmd: 'input' },
  obh_key: { d: 'Raw key for the front-end and play: ENTER, ESCAPE, SPACE, A..Z, ZERO..NINE, arrows, F1..F12, ...', p: { key: S('string', 'raylib name without KEY_'), action: S('string', 'press (one frame, default) | down | up', { enum: ['press', 'down', 'up'] }) }, req: ['key'], cmd: 'key' },
  obh_mouse: { d: 'Raw mouse: x,y are 640x480 canvas coordinates in the front-end, window pixels in play.', p: { x: S('number', 'x'), y: S('number', 'y'), button: S('string', 'left | right', { enum: ['left', 'right'] }), action: S('string', 'move | press | down | up', { enum: ['move', 'press', 'down', 'up'] }) }, req: ['x', 'y'], cmd: 'mouse' },
  obh_ui: { d: 'Jump the front-end to a screen (same names as --ui-screen: title main file options help save load audio video controls ...).', p: { screen: S('string', 'screen name') }, req: ['screen'], cmd: 'ui' },
  obh_screenshot: { d: 'Save the window as a PNG under out/ and return it as an image.', p: { path: S('string', 'out/<dir>/<name>.png, default out/ctl/shot-<tick>.png') }, cmd: 'screenshot', image: true },
  obh_state: { d: 'Sim state: tick, level, enemy counter, player, entities (active ones unless all).', p: { kinds: S('array', 'filter by kind names, e.g. ["tank","cobra"]', { items: { type: 'string' } }), all: S('boolean', 'include inactive slots'), colors: S('boolean', 'add screen position and the colour really drawn there for each entity on screen') }, cmd: 'state' },
  obh_dump: { d: 'Write the state to a JSON file under out/.', p: { path: S('string', 'out/<dir>/<name>.json'), kinds: S('array', 'filter', { items: { type: 'string' } }), all: S('boolean', 'include inactive slots') }, cmd: 'dump' },
  obh_events: { d: 'Game events (EV_*) emitted after tick `since`, from a ring of the last 4096.', p: { since: S('integer', 'tick, default 0') }, cmd: 'events' },
  obh_cheat: { d: 'Run a dev action: invulnerable, infinite_ammo, kill_next, kill_all, spawn (kind tank|apc1|apc2|apc3|jet|bomber|cobra|ch53|c130|soldier|crate, x, z or dist), level_set (-1 = debug room), set_daynight (value 0 day, 1 night, 2 night+searchlight), level_skip, force_game_over, seed_restart, time_pause, time_step, time_scale (value = exponent of 2), counters, hide_flash|shadows|particles|hud|gun|sky, set_shield (value 0..100), set_ammo (value 0..9999, weapon bullets|shells|missiles|flares, default all), refill (starting ammo), kill_level (kill every hostile of the level, incl. those still waiting), place (slot, x, z, optional y, yaw, pitch: move a unit, state untouched), hold (slot | kind | all, on: freeze the AI; aim_only keeps turret/timers running). spawn also takes optional yaw (degrees) and hold/aim_only.', p: { action: S('string', 'action name'), on: S('boolean', 'toggles, default true'), value: S('number', 'level, seed, ticks, ...'), kind: S('string', 'spawn kind'), x: S('number', 'world x'), z: S('number', 'world z'), dist: S('number', 'spawn distance in front of the gun, default 3000'), weapon: S('string', 'set_ammo: bullets | shells | missiles | flares'), slot: S('integer', 'place/hold: entity slot'), yaw: S('number', 'place/spawn: heading in degrees (optional)'), pitch: S('number', 'place: pitch degrees (optional)'), y: S('number', 'place: altitude (optional)'), hold: S('boolean', 'spawn: start frozen'), aim_only: S('boolean', 'hold/spawn: body frozen, turret and timers run'), all: S('boolean', 'hold: every hostile unit') }, req: ['action'], cmd: 'cheat' },
  obh_stats: { d: 'Counters: tick, level, game_state, enemy, enemy_total, killed, shield, ammo, active units per kind, events per type since the level started.', cmd: 'stats' },
  obh_record_start: { d: 'Write a PNG per drawn frame (every n-th tick in play) to a dir under out/ until obh_record_stop.', p: { dir: S('string', 'out/<dir>, default out/rec/<tick>'), every: S('integer', '1..1000, default 1') }, cmd: 'record_start' },
  obh_record_stop: { d: 'Stop recording; returns dir and frame count.', cmd: 'record_stop' },
  obh_audio_record_start: { d: 'Record the final audio mix (what the sound device plays, wall-clock) to a 16-bit stereo WAV under out/ until obh_audio_record_stop.', p: { path: S('string', 'out/<dir>/<name>.wav, default out/audio/rec-<tick>.wav') }, cmd: 'audio_record_start' },
  obh_audio_record_stop: { d: 'Stop the audio recording; returns frames written and the sample rate.', cmd: 'audio_record_stop' },
  obh_log_export: { d: 'Write the last commands plus per-tick hash/events of the last `last` ticks as JSONL under out/.', p: { path: S('string', 'out/<dir>/<name>.jsonl, default out/logs/ctl-<tick>.jsonl'), last: S('integer', 'ticks, 1..4096, default 600') }, cmd: 'log_export' },
  obh_run_test: { d: 'Run node:test play tests (`node --test --test-concurrency=1`; a separate game per test, not the attached one) and return {ok, exit, output} (the last 8000 chars of the report). target: a *.test.mjs file or dir under tests/play/ (default all).', p: { target: S('string', 'tests/play/<name>.test.mjs or dir') }, run: runTest },
  obh_quit: { d: 'Close the game (exit 0).', cmd: 'quit' },
};

async function callTool(name, args) {
  const t = TOOLS[name]; if (!t) throw new Error(`unknown tool ${name}`);
  const r = t.run ? await t.run(args) : await call(t.cmd, args);
  if (r.ok === false) throw new Error(r.error);
  delete r.id;                                                      // the request counter is bridge noise; state texts stay comparable
  const content = [{ type: 'text', text: JSON.stringify(r) }];
  if (t.image && r.path) content.push({ type: 'image', data: fs.readFileSync(path.resolve(root, r.path)).toString('base64'), mimeType: 'image/png' });
  if (t.cmd === 'quit') { await sleep(300); conn?.destroy(); }
  return content;
}

// ---- MCP over stdio ----
const send = (m) => process.stdout.write(JSON.stringify({ jsonrpc: '2.0', ...m }) + '\n');
const rl = readline.createInterface({ input: process.stdin });
rl.on('close', () => process.exit(0));
rl.on('line', async (line) => {
  let m; try { m = JSON.parse(line); } catch { return send({ id: null, error: { code: -32700, message: 'parse error' } }); }
  const { id, method, params = {} } = m;
  if (id === undefined) return;                                   // notifications (initialized, cancelled): no reply
  if (method === 'initialize') return send({ id, result: { protocolVersion: params.protocolVersion || '2024-11-05', capabilities: { tools: {} }, serverInfo: { name: 'obh', version: '0.1.0' } } });
  if (method === 'ping') return send({ id, result: {} });
  if (method === 'tools/list') return send({ id, result: { tools: Object.entries(TOOLS).map(([name, t]) => ({ name, description: t.d, inputSchema: { type: 'object', properties: t.p || {}, ...(t.req ? { required: t.req } : {}) } })) } });
  if (method === 'tools/call') {
    try { send({ id, result: { content: await callTool(params.name, params.arguments || {}) } }); }
    catch (e) { send({ id, result: { isError: true, content: [{ type: 'text', text: e.message }] } }); }
    return;
  }
  send({ id, error: { code: -32601, message: `method not found: ${method}` } });
});
process.on('exit', () => { try { if (child) process.kill(-child.pid); } catch {} });
process.on('SIGTERM', () => process.exit(0));
