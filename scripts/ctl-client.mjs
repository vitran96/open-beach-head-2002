// Control-channel client for the node:test play tests (SPEC-DEBUG-063, 077). Node built-ins only.
import net from 'node:net';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { SOFT_GPU } from './lib.mjs';

export const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// addr: a socket path, or `tcp:PORT` (the game does not listen there; Windows transport was dropped)
function connectOnce(addr) {
  return new Promise((res, rej) => {
    const s = addr.startsWith('tcp:') ? net.connect({ host: '127.0.0.1', port: +addr.slice(4) }) : net.connect(addr);
    s.once('connect', () => res(s)); s.once('error', rej);
  });
}

export async function connect(addr, { onSend, onRecv } = {}) {
  const s = await connectOnce(addr);
  let nextId = 1, buf = '';
  const waiting = new Map(), pushes = [];   // pushes: listeners for lines with an `event` key (subscribe, SPEC-DEBUG-082)
  const fail = (e) => { for (const w of waiting.values()) { clearTimeout(w.t); w.rej(e); } waiting.clear(); };
  s.on('data', (d) => {
    buf += d;
    for (let i; (i = buf.indexOf('\n')) >= 0;) {
      const line = buf.slice(0, i); buf = buf.slice(i + 1);
      let m; try { m = JSON.parse(line); } catch { continue; }
      onRecv?.(m);
      if (m.event) { for (const f of pushes) f(m); continue; }
      const w = waiting.get(m.id); if (w) { waiting.delete(m.id); clearTimeout(w.t); w.res(m); }
    }
  });
  s.on('close', () => fail(new Error('connection closed'))); s.on('error', () => {});
  return {
    call(cmd, args = {}, timeout = cmd === 'step' ? 120000 : 30000) {
      const id = nextId++, req = { id, cmd, ...args };
      return new Promise((res, rej) => {
        const t = setTimeout(() => { waiting.delete(id); rej(new Error(`no reply to ${cmd} in ${timeout / 1000}s`)); }, timeout);
        waiting.set(id, { res, rej, t });
        onSend?.(req); s.write(JSON.stringify(req) + '\n');
      });
    },
    onPush: (f) => { pushes.push(f); return () => pushes.splice(pushes.indexOf(f), 1); },
    close: () => s.destroy(),
  };
}

// Spawn the game through scripts/run.mjs in its own process group and attach to it.
// The game never sees the caller's BH_CONFIG_DIR/BH_SAVE_DIR: it gets private dirs (cfgDir/saveDir, or fresh temp ones),
// so a test or trace never reads or writes the user's ~/.config/obh or ~/.local/share/obh. Removed on kill unless BH_KEEP_PLAY_DIRS is set.
export async function launch({ level = 1, seed = 42, ui = false, size, sock, logFile, hooks, cfgDir, saveDir } = {}) {
  fs.mkdirSync(path.dirname(path.resolve(root, sock)), { recursive: true });
  fs.mkdirSync(path.dirname(path.resolve(root, logFile)), { recursive: true });
  fs.rmSync(path.resolve(root, sock), { force: true });
  const fd = fs.openSync(path.resolve(root, logFile), 'w');
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'obh-play-'));
  const cfg = cfgDir ?? path.join(tmp, 'cfg'), save = saveDir ?? path.join(tmp, 'save');
  fs.mkdirSync(cfg, { recursive: true }); fs.mkdirSync(save, { recursive: true });
  const args = [`${root}/scripts/run.mjs`, '--control', sock, '--hidden', '--level', String(level), '--seed', String(seed), ...(ui ? ['--ui'] : []), ...(size ? ['--size', size] : [])];
  const env = { ...process.env, ...SOFT_GPU, BH_CONFIG_DIR: cfg, BH_SAVE_DIR: save };   // CPU renderers only (VL-07)
  const child = spawn(process.execPath, args, { cwd: root, env, stdio: ['ignore', fd, fd], detached: true });
  let exited = false; child.once('exit', () => { exited = true; });
  const killNow = () => { try { process.kill(-child.pid, 'SIGKILL'); } catch {} };
  const onSig = () => { killNow(); process.exit(130); };   // no leaked game on exit, Ctrl-C or kill (VL-08)
  process.once('exit', killNow); process.once('SIGINT', onSig); process.once('SIGTERM', onSig);
  const kill = () => {
    killNow(); process.off('exit', killNow); process.off('SIGINT', onSig); process.off('SIGTERM', onSig);
    if (!process.env.BH_KEEP_PLAY_DIRS) fs.rmSync(tmp, { recursive: true, force: true });
  };
  for (let i = 0; i < 300; i++) {
    if (exited) throw new Error(`the game exited while starting (see ${logFile})`);
    await sleep(200);
    try { const c = await connect(path.resolve(root, sock), hooks); return { ...c, kill, exited: () => exited, pid: child.pid, cfgDir: cfg, saveDir: save }; } catch {}
  }
  kill(); throw new Error(`no control socket after 60 s (see ${logFile})`);
}
