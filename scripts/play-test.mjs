#!/usr/bin/env node
// Play-test runner over the control channel (SPEC-DEBUG-062..072, ADR-0019).
// Usage: node scripts/play-test.mjs [CASE|DIR ...] [--update-baseline] [--replay BUNDLE_DIR] [--keep] [--selftest]
// Run it outside `nix develop`, like scripts/run.mjs. Everything it writes lives under out/.
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { pathToFileURL } from 'node:url';
import { launch, root } from './ctl-client.mjs';

const R = (p) => path.resolve(root, p);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const sub = (v, vars) => JSON.parse(JSON.stringify(v).replaceAll('"$slot"', JSON.stringify(vars.slot ?? null)));   // "$slot" -> saved slot number

// ---- PNG: 8-bit RGB/RGBA, non-interlaced (SPEC-DEBUG-067) ----
export function decodePng(buf) {
  assert(buf.length > 33 && buf.readUInt32BE(0) === 0x89504e47, 'not a PNG');
  let w, h, bpp, idat = [];
  for (let o = 8; o < buf.length;) {
    const len = buf.readUInt32BE(o), type = buf.toString('latin1', o + 4, o + 8), d = buf.subarray(o + 8, o + 8 + len);
    if (type === 'IHDR') {
      w = d.readUInt32BE(0); h = d.readUInt32BE(4);
      assert(d[8] === 8 && (d[9] === 2 || d[9] === 6) && d[12] === 0, `unsupported PNG (depth ${d[8]}, color ${d[9]}, interlace ${d[12]})`);
      bpp = d[9] === 2 ? 3 : 4;
    } else if (type === 'IDAT') idat.push(d);
    o += 12 + len;
  }
  const raw = zlib.inflateSync(Buffer.concat(idat)), stride = w * bpp, out = Buffer.alloc(h * stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], src = y * (stride + 1) + 1, dst = y * stride;
    for (let i = 0; i < stride; i++) {
      const a = i >= bpp ? out[dst + i - bpp] : 0, b = y ? out[dst - stride + i] : 0, c = y && i >= bpp ? out[dst - stride + i - bpp] : 0;
      const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
      const pred = [0, a, b, (a + b) >> 1, pa <= pb && pa <= pc ? a : pb <= pc ? b : c][f];
      assert(f <= 4, `bad PNG filter ${f}`);
      out[dst + i] = (raw[src + i] + pred) & 255;
    }
  }
  return { w, h, bpp, data: out };
}

// share of pixels with any RGB channel differing by more than 24; 1 when the sizes differ
export function pngDiff(a, b) {
  if (a.w !== b.w || a.h !== b.h) return 1;
  let bad = 0;
  for (let p = 0; p < a.w * a.h; p++)
    for (let c = 0; c < 3; c++) if (Math.abs(a.data[p * a.bpp + c] - b.data[p * b.bpp + c]) > 24) { bad++; break; }
  return bad / (a.w * a.h);
}

function selftest() {
  const crc = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xedb88320 & -(c & 1)); } return ~c >>> 0; };
  const chunk = (t, d) => { const h = Buffer.alloc(8); h.writeUInt32BE(d.length); h.write(t, 4, 'latin1'); const c = Buffer.alloc(4); c.writeUInt32BE(crc(Buffer.concat([h.subarray(4), d]))); return Buffer.concat([h, d, c]); };
  const px = [[10, 20, 30, 255, 40, 50, 60, 255], [70, 80, 90, 255, 100, 110, 120, 255], [130, 140, 150, 255, 160, 170, 180, 255]];   // 2x3 RGBA
  const rows = px.map((r, y) => {                                   // filters 0 (none), 1 (sub), 2 (up) exercise the decoder; real shots cover 3 and 4
    const f = [0, 1, 2][y], o = Buffer.from([f, ...r]);
    for (let i = 4 * 2; i >= 1; i--) o[i] = (o[i] - (f === 1 && i > 4 ? o[i - 4] : 0) - (f === 2 ? px[y - 1][i - 1] : 0)) & 255;
    return o;
  });
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(2, 0); ihdr.writeUInt32BE(3, 4); ihdr[8] = 8; ihdr[9] = 6;
  const png = Buffer.concat([Buffer.from('89504e470d0a1a0a', 'hex'), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(Buffer.concat(rows))), chunk('IEND', Buffer.alloc(0))]);
  const d = decodePng(png);
  assert.deepEqual([d.w, d.h, [...d.data]], [2, 3, px.flat()]);
  assert.equal(pngDiff(d, d), 0);
  const e = decodePng(png); e.data[0] = 200;
  assert(pngDiff(d, e) > 0.1 && pngDiff(d, { ...e, w: 3 }) === 1);
  console.log('selftest ok');
}

// ---- predicates (SPEC-DEBUG-066) ----
const OPS = { eq: (a, b) => a === b, ne: (a, b) => a !== b, lt: (a, b) => a < b, le: (a, b) => a <= b, gt: (a, b) => a > b, ge: (a, b) => a >= b };
async function evalPred(t, pred) {
  const src = pred.source || 'state';
  let v = await t.call(src === 'events' ? 'events' : src, src === 'events' ? { since: 0 } : {});
  if (pred.count) {
    const items = (src === 'events' ? v.events : v.entities) || [];
    v = items.filter((it) => Object.entries(pred.count).every(([k, x]) => it[k] === x)).length;
  } else if (pred.path) for (const k of pred.path.split('.')) v = v?.[k];
  const op = Object.keys(OPS).find((o) => o in pred);
  assert(op, `predicate has no comparison: ${JSON.stringify(pred)}`);
  return { ok: OPS[op](v, pred[op]), v, text: `${pred.path || JSON.stringify(pred.count)} ${op} ${JSON.stringify(pred[op])}` };
}

// ---- one case ----
const hasFfmpeg = () => spawnSync('ffmpeg', ['-version'], { stdio: 'ignore' }).status === 0;
const png = (p) => decodePng(fs.readFileSync(R(p)));

async function runStep(t, step0) {
  if (typeof step0 === 'function') return step0(t);
  const s = sub(step0, t.vars), { run, name } = t;
  const call = (c, a) => t.call(c, a);
  if ('step' in s) return call('step', { n: s.step });
  if ('launch' in s) return call('level', { n: s.launch.level ?? 1, seed: s.launch.seed });
  if ('input' in s) return call('input', { game: s.input, ticks: s.ticks ?? 1 });
  if ('key' in s) return call('key', { key: s.key, ...(s.action && { action: s.action }) });
  if ('mouse' in s) return call('mouse', s.mouse);
  if ('ui' in s) return call('ui', { screen: s.ui });
  if ('cheat' in s) { const { cheat, ...a } = s; return call('cheat', { action: cheat, ...a }); }
  if ('spawn' in s) { const { spawn, ...a } = s; return call('cheat', { action: 'spawn', kind: spawn, ...a }); }
  if ('assert' in s) { const r = await evalPred(t, s.assert); t.assert(r.ok, `assert ${r.text}, got ${JSON.stringify(r.v)}`); return; }
  if ('wait_until' in s) {
    const limit = s.timeout ?? 600, every = s.every ?? 10;
    let r; for (let waited = 0; ; waited += every) {
      r = await evalPred(t, s.wait_until); if (r.ok) return;
      t.assert(waited < limit, `wait_until ${r.text} not true after ${limit} ticks, last value ${JSON.stringify(r.v)}`);
      await call('step', { n: every });
    }
  }
  if ('screenshot' in s) {
    const rel = `out/play/${run}/${name}/${s.screenshot}.png`, base = `out/play/baselines/${name}/${s.screenshot}.png`;
    await call('screenshot', { path: rel }); t.artifacts.push(rel);
    if (!s.compare) return;
    if (!fs.existsSync(R(base)) || t.update) { fs.mkdirSync(path.dirname(R(base)), { recursive: true }); fs.copyFileSync(R(rel), R(base)); t.notes.push(`baseline written: ${base}`); return; }
    const d = pngDiff(png(rel), png(base)), tol = s.tolerance ?? 0.02;
    t.assert(d <= tol, `screenshot ${s.screenshot} differs from baseline in ${(d * 100).toFixed(2)}% of pixels (tolerance ${tol * 100}%)`);
    return;
  }
  if ('record_start' in s) {
    t.recDir = `out/rec/${run}/${name}/${++t.recN}`; t.recEvery = s.record_start.every ?? 1;
    return call('record_start', { dir: t.recDir, every: s.record_start.every ?? 1 });
  }
  if ('record_stop' in s) {
    const r = await call('record_stop', {}), every = t.recEvery; t.artifacts.push(t.recDir);
    if (!hasFfmpeg()) { t.notes.push('ffmpeg not found, frames only'); return r; }
    const enc = (out, extra = []) => spawnSync('ffmpeg', ['-y', '-loglevel', 'error', '-framerate', String(34 / every), '-i', R(`${t.recDir}/f%06d.png`), ...extra, R(`${t.recDir}/${out}`)]);
    if (enc('video.mp4', ['-pix_fmt', 'yuv420p']).status === 0) t.artifacts.push(`${t.recDir}/video.mp4`); else t.notes.push('ffmpeg failed to encode video.mp4');
    if (s.record_stop.gif && enc('video.gif').status === 0) t.artifacts.push(`${t.recDir}/video.gif`);
    return r;
  }
  if ('log_export' in s) { const p = `out/logs/${run}/${name}-game.jsonl`; t.artifacts.push(p); return call('log_export', { path: p, ...s.log_export }); }
  if ('cmd' in s) { const { cmd, ...a } = s; return call(cmd, a); }
  throw new Error(`unknown step ${JSON.stringify(step0)}`);
}

async function runCase(c, run, opts) {
  const name = c.name, t0 = Date.now(), logPath = `out/logs/${run}/${name}.jsonl`, deadline = t0 + (c.timeout ?? 120) * 1000;
  fs.mkdirSync(R(`out/logs/${run}`), { recursive: true });
  const logFd = fs.openSync(R(logPath), 'w'), script = [];
  const logLine = (o) => fs.writeSync(logFd, JSON.stringify({ t: Date.now() - t0, ...o }) + '\n');
  const res = { name, ok: true, error: '', ticks: 0, ms: 0, artifacts: [logPath], notes: [] };
  let g;
  const t = { run, name, vars: {}, artifacts: res.artifacts, notes: res.notes, update: opts.update, recN: 0 };
  t.assert = (cond, msg) => { if (!cond) throw new Error(msg || 'assertion failed'); };
  t.call = async (cmd, args = {}) => {
    t.assert(Date.now() < deadline, `case timeout (${c.timeout ?? 120} s)`);
    const r = await g.call(cmd, args);
    if (r.tick !== undefined) res.ticks = r.tick;
    if (!r.ok) throw new Error(`${cmd} failed: ${r.error}`);
    if (cmd === 'cheat' && /slot (\d+)/.test(r.result || '')) t.vars.slot = +/slot (\d+)/.exec(r.result)[1];
    script.push({ req: { cmd, ...args }, hash: cmd === 'step' ? r.hash : undefined });
    return r;
  };
  t.state = () => t.call('state');
  const logFile = `out/logs/${run}/${name}.game.log`;
  try {
    g = await launch({ level: c.level, seed: c.seed, ui: c.ui, sock: `out/ctl/test-${name}.sock`, logFile, hooks: { onSend: (m) => logLine({ send: m }), onRecv: (m) => logLine({ recv: m }) } });
    await t.call('pause', { on: true });
    if (!c.ui) await t.call('level', { n: c.level, seed: c.seed });
    for (const s of c.steps) await runStep(t, s);
  } catch (e) {
    res.ok = false; res.error = e.message;
    const dir = `out/logs/${run}/${name}-fail`; fs.mkdirSync(R(dir), { recursive: true }); res.artifacts.push(dir);
    const put = (f, d) => fs.writeFileSync(R(`${dir}/${f}`), d);
    put('error.txt', `${e.stack}\n`); put('case.json', JSON.stringify(c, null, 1));
    put('script.jsonl', script.map((x) => JSON.stringify(x)).join('\n') + '\n');
    if (fs.existsSync(R(logFile))) fs.copyFileSync(R(logFile), R(`${dir}/game.log`));
    if (g) for (const [cmd, a] of [['log_export', { path: `${dir}/game.jsonl`, last: 600 }], ['dump', { path: `${dir}/state.json` }], ['screenshot', { path: `${dir}/last.png` }]]) {
      try { await g.call(cmd, a, 10000); } catch {}
    }
  }
  if (g && !(opts.keep && opts.last)) { try { await g.call('quit', {}, 3000); } catch {} await sleep(300); g.kill(); g.close(); }
  else if (g) res.notes.push(`game left running on out/ctl/test-${name}.sock`);
  fs.closeSync(logFd);
  res.ms = Date.now() - t0;
  if (!res.ok && c.known_bug) { res.known = true; res.notes.push(`known bug: ${c.known_bug}`); }
  return res;
}

// ---- replay (SPEC-DEBUG-071) ----
async function replay(dir) {
  const c = JSON.parse(fs.readFileSync(`${dir}/case.json`, 'utf8'));
  const lines = fs.readFileSync(`${dir}/script.jsonl`, 'utf8').trim().split('\n').filter(Boolean).map((l) => JSON.parse(l));
  const g = await launch({ level: c.level, seed: c.seed, ui: c.ui, sock: 'out/ctl/test-replay.sock', logFile: 'out/ctl/replay.game.log' });
  let msg = 'replay identical', ok = true;
  try {
    for (const [i, { req: { cmd, ...a }, hash }] of lines.entries()) {
      const r = await g.call(cmd, a);
      if (hash !== undefined && r.hash !== hash) { ok = false; msg = `replay differs at script line ${i + 1} (step, tick ${r.tick}): hash ${r.hash} vs recorded ${hash}`; break; }
    }
  } finally { try { await g.call('quit', {}, 3000); } catch {} await sleep(300); g.kill(); g.close(); }
  console.log(msg);
  return ok ? 0 : 1;
}

// ---- main ----
async function loadCase(f) {
  const base = path.basename(f).replace(/\.(json|mjs)$/, '');
  const o = f.endsWith('.mjs') ? (await import(pathToFileURL(path.resolve(f)))).default : JSON.parse(fs.readFileSync(f, 'utf8'));
  return { level: 1, seed: 42, ui: false, ...o, name: (o.name || base).replace(/[^\w.-]/g, '_') };
}

async function main() {
  const argv = process.argv.slice(2), opts = { update: false, keep: false }, targets = [];
  let replayDir;
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--update-baseline') opts.update = true; else if (a === '--keep') opts.keep = true;
    else if (a === '--selftest') return selftest();
    else if (a === '--replay') replayDir = argv[++i];
    else if (a.startsWith('--')) { console.error(`unknown option ${a}`); return 2; }
    else targets.push(a);
  }
  if (replayDir) { if (!fs.existsSync(`${replayDir}/script.jsonl`)) { console.error('--replay needs a bundle dir with script.jsonl'); return 2; } return replay(replayDir); }
  const files = [];
  for (const tg of targets.length ? targets : ['tests/play']) {
    if (!fs.existsSync(tg)) { console.error(`no such case or dir: ${tg}`); return 2; }
    if (fs.statSync(tg).isDirectory()) files.push(...fs.readdirSync(tg).filter((f) => /\.(json|mjs)$/.test(f)).sort().map((f) => path.join(tg, f)));
    else files.push(tg);
  }
  if (!files.length) { console.error('no cases found'); return 2; }
  const run = new Date().toISOString().replace(/[-:]/g, '').replace('T', '-').slice(0, 15);
  const results = [];
  for (const [i, f] of files.entries()) {
    let c; try { c = await loadCase(f); } catch (e) { console.error(`${f}: ${e.message}`); return 2; }
    process.stderr.write(`running ${c.name} ...\n`);
    results.push(await runCase(c, run, { ...opts, last: i === files.length - 1 }));
  }
  fs.mkdirSync(R(`out/play/${run}`), { recursive: true });
  fs.writeFileSync(R(`out/play/${run}/report.json`), JSON.stringify({ run, cases: results.map(({ known, ...r }) => ({ ...r, known_bug: !!known })) }, null, 1));
  const w = Math.max(4, ...results.map((r) => r.name.length));
  console.log(`${'case'.padEnd(w)}  result      ticks  wall    first error`);
  for (const r of results) console.log(`${r.name.padEnd(w)}  ${(r.ok ? 'PASS' : r.known ? 'KNOWN-FAIL' : 'FAIL').padEnd(10)}  ${String(r.ticks).padStart(5)}  ${(r.ms / 1000).toFixed(1).padStart(4)}s  ${r.error.split('\n')[0]}${r.notes.length ? ` [${r.notes.join('; ')}]` : ''}`);
  console.log(`report: out/play/${run}/report.json`);
  return results.every((r) => r.ok || r.known) ? 0 : 1;
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) process.exit(await main());
