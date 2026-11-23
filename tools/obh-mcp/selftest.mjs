#!/usr/bin/env node
// End-to-end check of the control channel and the MCP bridge (SPEC-DEBUG-047, 048, 042). Exits 0 when everything holds.
// Needs a built game, out/assets and a display (run it like scripts/run.mjs does, outside `nix develop`).
import net from 'node:net';
import fs from 'node:fs';
import { spawn, spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const SOCK = `${root}/out/ctl/obh.sock`;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };
const kids = [];
process.on('exit', () => { for (const k of kids) try { process.kill(-k.pid); } catch {} });
const timer = setTimeout(() => { console.log('FAIL selftest timed out'); process.exit(1); }, 240000); timer.unref();

// ---- 048: a plain run creates no socket ----
fs.rmSync(SOCK, { force: true });
const plain = spawnSync(process.execPath, [`${root}/scripts/run.mjs`, '--headless-check'], { cwd: root, encoding: 'utf8' });
check(plain.status === 0 && !fs.existsSync(SOCK), 'a plain run (--headless-check) creates no control socket (048)');

// ---- raw protocol checks against a game started by hand ----
const startGame = (args) => { const k = spawn(process.execPath, [`${root}/scripts/run.mjs`, ...args], { cwd: root, stdio: 'ignore', detached: true }); kids.push(k); return k; };
async function raw() {                                           // one connection with a line reader
  for (let i = 0; i < 300; i++) {
    try {
      const s = await new Promise((res, rej) => { const c = net.connect(SOCK); c.once('connect', () => res(c)); c.once('error', rej); });
      const q = []; let buf = '', closed = false, wake = null;
      s.on('data', (d) => { buf += d; for (let j; (j = buf.indexOf('\n')) >= 0;) { q.push(JSON.parse(buf.slice(0, j))); buf = buf.slice(j + 1); } wake?.(); });
      s.on('close', () => { closed = true; wake?.(); }); s.on('error', () => {});
      const next = async () => { for (let t = 0; t < 400 && !q.length && !closed; t++) await new Promise((r) => { wake = r; setTimeout(r, 25); }); return q.shift(); };
      return { s, next, isClosed: () => closed, call: async (o) => { s.write(JSON.stringify(o) + '\n'); return next(); } };
    } catch { await sleep(200); }
  }
  throw new Error('no control socket');
}
const g1 = startGame(['--control', '--hidden', '--level', '1', '--seed', '42']);
const a = await raw();
let r = await a.call({ id: 1, cmd: 'hello' });
check(r?.ok && r.screen === 'play' && r.level === 1 && r.seed === 42 && r.cmds.includes('cheat'), 'hello: play, level 1, seed 42');
const st = fs.statSync(SOCK), dirMode = fs.statSync(`${root}/out/ctl`).mode & 0o777;
check((st.mode & 0o777) === 0o600 && dirMode === 0o700, 'socket mode 600, directory 700 (020)');
const b = await raw();
r = await b.next();
check(r && r.ok === false && r.error === 'busy', 'a second connection gets busy (021)');
r = await a.call({ id: 2, cmd: 'screenshot', path: '../x.png' });
check(r?.ok === false && !fs.existsSync(`${root}/../x.png`), 'screenshot path ../x.png refused (023)');
r = await a.call({ id: 3, cmd: 'nope' }); check(r?.ok === false, 'unknown cmd answers an error and keeps the connection');
r = await a.call({ id: 4, cmd: 'step', n: 0 }); check(r?.ok === false, 'range check: step n=0 refused');
a.s.write(JSON.stringify({ id: 5, cmd: 'hello', pad: 'x'.repeat(70000) }) + '\n');
r = await a.next(); await sleep(300);
check(r?.ok === false && a.isClosed(), 'a 70 KB line is rejected and the client dropped (023)');
const c = await raw();
r = await c.call({ id: 6, cmd: 'quit' }); check(r?.ok === true, 'quit replies');
await sleep(2000);
check(!fs.existsSync(SOCK), 'socket unlinked on exit');

// ---- the MCP bridge: spawn the game through obh_launch and run the 047 scenario ----
const srv = spawn(process.execPath, [`${root}/tools/obh-mcp/server.mjs`], { cwd: root, stdio: ['pipe', 'pipe', 'inherit'] });
let sbuf = ''; const pending = new Map(); let mid = 1;
srv.stdout.on('data', (d) => { sbuf += d; for (let i; (i = sbuf.indexOf('\n')) >= 0;) { const m = JSON.parse(sbuf.slice(0, i)); sbuf = sbuf.slice(i + 1); pending.get(m.id)?.(m); } });
const rpc = (method, params) => new Promise((res) => { const id = mid++; pending.set(id, res); srv.stdin.write(JSON.stringify({ jsonrpc: '2.0', id, method, params }) + '\n'); });
const tool = async (name, args = {}) => { const m = await rpc('tools/call', { name, arguments: args }); const t = m.result.content.find((x) => x.type === 'text').text; return { err: !!m.result.isError, text: t, json: m.result.isError ? null : JSON.parse(t), content: m.result.content }; };

let m = await rpc('initialize', { protocolVersion: '2024-11-05', capabilities: {}, clientInfo: { name: 'selftest', version: '0' } });
check(m.result?.serverInfo?.name === 'obh', 'MCP initialize');
m = await rpc('tools/list', {});
const names = m.result.tools.map((t) => t.name);
check(['obh_launch', 'obh_step', 'obh_screenshot', 'obh_cheat', 'obh_state', 'obh_quit'].every((n) => names.includes(n)) && m.result.tools.every((t) => t.inputSchema.type === 'object'), 'tools/list carries the tool table');
let t = await tool('obh_state'); check(t.err && /not running/.test(t.text), 'tool error before launch: not running, call obh_launch (045)');
t = await tool('obh_launch', { level: 1, seed: 42, hidden: true }); check(!t.err && t.json.level === 1, 'obh_launch starts the game');
await tool('obh_pause');
const script = async () => {                                     // restart, then a fixed input script; returns the state text
  await tool('obh_seed', { value: 42 });
  await tool('obh_step', { n: 100 });
  await tool('obh_input', { game: { fire: true }, ticks: 30 });
  await tool('obh_step', { n: 30 });
  await tool('obh_cheat', { action: 'spawn', kind: 'cobra' });
  await tool('obh_step', { n: 5 });
  return (await tool('obh_state')).text;
};
const before = (await tool('obh_seed', { value: 42 })) && (await tool('obh_step', { n: 100 }), (await tool('obh_state')).json);
t = await tool('obh_screenshot', { path: 'out/selftest/shot.png' });
check(!t.err && t.content.some((x) => x.type === 'image') && fs.statSync(`${root}/out/selftest/shot.png`).size > 1000, 'screenshot is written and returned as an image');
await tool('obh_input', { game: { fire: true }, ticks: 30 }); await tool('obh_step', { n: 30 });
const after = (await tool('obh_state')).json;
check(after.player.bullets < before.player.bullets, `fire for 30 ticks lowers bullets (${before.player.bullets} -> ${after.player.bullets})`);
t = await tool('obh_cheat', { action: 'spawn', kind: 'cobra' }); await tool('obh_step', { n: 2 });
t = await tool('obh_state', { kinds: ['cobra'] });
check(t.json.entities.some((e) => e.kind === 'cobra' && e.active), 'spawned cobra shows in state');
t = await tool('obh_screenshot', { path: '../x.png' }); check(t.err, 'bridge: ../ screenshot path is a tool error');
const s1 = await script(), s2 = await script();
if (s1 !== s2) { const i = [...s1].findIndex((ch, k) => ch !== s2[k]); console.log(`  first difference at ${i}:\n  ${s1.slice(Math.max(0, i - 120), i + 60)}\n  ${s2.slice(Math.max(0, i - 120), i + 60)}`); }
check(s1 === s2 && s1.length > 200, 'determinism: same seed and inputs give identical state text (042)');
t = await tool('obh_quit'); check(!t.err, 'obh_quit');
await sleep(2000);
check(!fs.existsSync(SOCK), 'game exited, socket gone');
srv.kill();
console.log(failed ? `selftest FAILED (${failed})` : 'selftest passed');
process.exit(failed ? 1 : 0);
