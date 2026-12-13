#!/usr/bin/env node
// Browser smoke test of the web builds (ADR-0018): serves out/web and out/web-static with a tiny node:http server (static one under a
// /obh-test/ sub-path, like Pages), opens each in headless Chromium (Playwright from the nix shell: PLAYWRIGHT_DRIVER_DIR,
// PLAYWRIGHT_BROWSERS_PATH), clicks Start and checks: no console/page errors, canvas not blank, title screen, level 1 via ?play=1&level=1.
// Also checks the import screen (assets.json hidden, game folder chosen through the picker) on web-static.
// Usage: node scripts/test-web.mjs [web] [web-static]     screenshots -> out/verify/web/
import { createServer } from 'node:http';
import { createReadStream, existsSync, readFileSync, mkdirSync, statSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { fileURLToPath, pathToFileURL } from 'node:url';
import path from 'node:path';
import { spawnSync } from 'node:child_process';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
if (!process.env.PLAYWRIGHT_DRIVER_DIR) {   // playwright lives in the nix shell
  const r = spawnSync('nix', ['develop', '--offline', '-c', process.execPath, ...process.argv.slice(1)], { stdio: 'inherit' });
  process.exit(r.status ?? 1);
}
const { chromium } = await import(pathToFileURL(`${process.env.PLAYWRIGHT_DRIVER_DIR}/index.mjs`).href);
const MIME = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json', '.data': 'application/octet-stream', '.txt': 'text/plain' };
const shots = `${root}/out/verify/web`; mkdirSync(shots, { recursive: true });

function serve(dir, prefix) {
  const srv = createServer((req, res) => {
    const u = decodeURIComponent(new URL(req.url, 'http://x').pathname);
    if (!u.startsWith(prefix)) { res.writeHead(404).end(); return; }
    let f = path.join(dir, u.slice(prefix.length) || '/');
    if (!f.startsWith(dir)) { res.writeHead(403).end(); return; }
    if (existsSync(f) && statSync(f).isDirectory()) f = path.join(f, 'index.html');
    if (!existsSync(f)) { res.writeHead(404).end(); return; }
    res.writeHead(200, { 'content-type': MIME[path.extname(f)] || 'application/octet-stream', 'content-length': statSync(f).size });
    createReadStream(f).pipe(res);
  });
  return new Promise(r => srv.listen(0, '127.0.0.1', () => r(srv)));
}

let fails = 0;
const check = (ok, msg) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${msg}`); if (!ok) fails++; };

// fraction of non-black pixels and number of distinct (coarse) colours of a PNG, decoded in the page
const stats = (page, png) => page.evaluate(async b64 => {
  const bmp = await createImageBitmap(await (await fetch('data:image/png;base64,' + b64)).blob());
  const c = new OffscreenCanvas(bmp.width, bmp.height), g = c.getContext('2d'); g.drawImage(bmp, 0, 0);
  const d = g.getImageData(0, 0, bmp.width, bmp.height).data; let lit = 0; const seen = new Set();
  for (let i = 0; i < d.length; i += 4 * 7) { if (d[i] + d[i + 1] + d[i + 2] > 24) lit++; seen.add((d[i] >> 4) << 8 | (d[i + 1] >> 4) << 4 | d[i + 2] >> 4); }
  return { lit: lit / (d.length / 28), colours: seen.size };
}, png.toString('base64'));

async function visit(browser, name, url, { importDir, wait = 8000, after } = {}) {
  const ctx = await browser.newContext({ viewport: { width: 1024, height: 768 } });
  const page = await ctx.newPage(), errors = [];
  page.on('console', m => { if (process.env.VERBOSE) console.log(`[${name}] ${m.type()}: ${m.text()}`); if (m.type() === 'error') errors.push(m.text()); });
  page.on('response', r => process.env.VERBOSE && r.status() >= 400 && console.log(`[${name}] HTTP ${r.status()} ${r.url()}`));
  page.on('requestfailed', r => process.env.VERBOSE && console.log(`[${name}] request failed ${r.url()}`));
  page.on('pageerror', e => { errors.push(String(e)); if (process.env.VERBOSE) console.log(`[${name}] pageerror ${e.stack}`); });
  if (importDir) await page.route('**/assets.json', r => r.fulfill({ status: 200, contentType: 'application/json', body: '{"scripts":[]}' }));
  await page.goto(url);
  if (importDir) {
    await page.waitForSelector('#import:not([hidden])');
    await page.setInputFiles('#pick', importDir);
    await page.waitForFunction(() => !document.getElementById('start').disabled, null, { timeout: 120000 });
    check(true, `${name}: import screen accepted the game folder`);
  } else await page.waitForFunction(() => !document.getElementById('start').disabled, null, { timeout: 30000 });
  await page.click('#start');
  await page.waitForFunction(() => window.__obh && window.__obh.started, null, { timeout: 180000 });
  await page.waitForTimeout(wait);
  const png = await page.screenshot({ path: `${shots}/${name}.png` });
  const s = await stats(page, png);
  check(s.lit > 0.2 && s.colours > 12, `${name}: canvas not blank (lit ${(s.lit * 100).toFixed(0)}%, ${s.colours} colours)`);
  if (after) await after(page, png);
  check(errors.length === 0, `${name}: no console errors${errors.length ? ' -> ' + errors.slice(0, 3).join(' | ') : ''}`);
  await ctx.close();
  return png;
}

const want = process.argv.slice(2).filter(a => !a.startsWith('-'));
const variants = [['web', '/'], ['web-static', '/obh-test/']].filter(([v]) => !want.length || want.includes(v));
// The nix-provided Chromium starts but exposes no WebGL2 here (GPU process finds no GL/Vulkan backend, even with SwiftShader flags),
// so candidates are probed in order: $OBH_CHROMIUM, the system chromium, then nix's.
const FLAGS = ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--autoplay-policy=no-user-gesture-required'];
let browser = null;
for (const exe of [process.env.OBH_CHROMIUM, '/usr/bin/chromium-browser', '/usr/bin/chromium', null].filter(e => e !== undefined && (e === null || existsSync(e)))) {
  const b = await chromium.launch({ ...(exe ? { executablePath: exe } : { channel: 'chromium' }), args: FLAGS }).catch(() => null);
  if (!b) continue;
  const pg = await b.newPage();
  const ok = await pg.evaluate(() => !!document.createElement('canvas').getContext('webgl2'));
  if (ok) { browser = b; console.log(`browser: ${exe || 'playwright chromium (nix)'} ${b.version()}`); break; }
  await b.close();
}
if (!browser) { console.error('no Chromium with WebGL2 found (set OBH_CHROMIUM=/path/to/chrome)'); process.exit(2); }
for (const [v, prefix] of variants) {
  const dir = `${root}/out/${v}`;
  if (!existsSync(`${dir}/index.html`)) { check(false, `${v}: not built (node scripts/build.mjs --${v})`); continue; }
  const srv = await serve(dir, prefix), base = `http://127.0.0.1:${srv.address().port}${prefix}`;
  const hasAssets = JSON.parse(readFileSync(`${dir}/assets.json`, 'utf8')).scripts.length > 0;
  check(existsSync(`${dir}/LICENSE`) && existsSync(`${dir}/THIRD-PARTY-LICENSES.txt`), `${v}: LICENSE + THIRD-PARTY-LICENSES.txt present`);
  if (v === 'web-static') check(existsSync(`${dir}/.nojekyll`) && existsSync(`${dir}/sw.js`), `${v}: .nojekyll + sw.js present`);
  if (hasAssets) {
    const title = await visit(browser, `${v}-title`, `${base}?screen=title`, {
      after: async (page, png0) => {
        await page.mouse.move(512, 700, { steps: 5 });
        await page.waitForTimeout(300);
        const st = await page.evaluate(() => window.__obh);
        const png1 = await page.screenshot();
        check(st.mx === 512 && st.my === 700 && st.hover > 0 && !png0.equals(png1), `${v}-title: mouse move tracks cursor and hover (${st.hover})`);
      }
    });
    const lvl = await visit(browser, `${v}-level1`, `${base}?play=1&level=1`, {
      wait: 12000,
      after: async page => {
        const a = await page.evaluate(() => window.__obh);
        await page.mouse.move(200, 384);
        await page.mouse.move(600, 300, { steps: 10 });
        await page.waitForTimeout(300);
        const b = await page.evaluate(() => window.__obh);
        check(b.yaw !== a.yaw && b.pitch !== a.pitch, `${v}-level1: mouse move aims (${a.yaw.toFixed(1)},${a.pitch.toFixed(1)} -> ${b.yaw.toFixed(1)},${b.pitch.toFixed(1)})`);
      }
    });
    check(!title.equals(lvl), `${v}: level 1 differs from the title screen`);
  } else console.log(`note ${v}: built without assets, skipping the play checks`);
  if (v === 'web-static' && existsSync(`${root}/out/assets/BH2Game`)) await visit(browser, `${v}-import`, `${base}?screen=title`, { importDir: `${root}/out/assets` });
  srv.close();
}
await browser.close();
console.log(fails ? `${fails} check(s) failed` : 'web tests passed');
process.exit(fails ? 1 : 0);
