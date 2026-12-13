// Assemble a web output dir from out/build-web (ADR-0018). Used by build.mjs; not run directly.
//   plain  (out/web):        index.html obh.js obh.wasm [assets.json obh-assets-N.js/.data] LICENSE THIRD-PARTY-LICENSES.txt
//   static (out/web-static): the same plus .nojekyll and sw.js (service worker, cache-first, relative scope)
// Assets (when present) are packed into <= CHUNK_MB data files with emscripten's file_packager, so no file nears
// GitHub Pages' 100 MB per-file limit. assets.json lists the loader scripts; without it the page shows its import screen.
import { spawnSync } from 'node:child_process';
import { copyFileSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { RUNTIME_ASSET_DIRS, assetRoot } from './lib.mjs';
import { emitLicenses } from './licenses.mjs';

const CHUNK_MB = 80;

export const chunk = (files, limit) => {   // files: [{rel, size}] -> [[...], ...] each chunk <= limit bytes (a single bigger file gets its own chunk)
  const out = []; let cur = [], sz = 0;
  for (const f of files) { if (cur.length && sz + f.size > limit) { out.push(cur); cur = []; sz = 0; } cur.push(f); sz += f.size; }
  if (cur.length) out.push(cur);
  return out;
};
console.assert(chunk([{ size: 5 }, { size: 5 }, { size: 5 }], 10).length === 2 && chunk([{ size: 20 }], 10).length === 1, 'chunk self-check');

function listAssets(root) {
  const base = assetRoot(root), files = [];
  const walk = (d, rel) => { for (const e of readdirSync(`${base}/${d}`, { withFileTypes: true })) {
    const r = `${rel}/${e.name}`;
    if (e.isDirectory()) walk(`${d}/${e.name}`, r); else if (!/^BH2\.exe$/i.test(e.name)) files.push({ rel: r, src: `${base}/${d}/${e.name}`, size: statSync(`${base}/${d}/${e.name}`).size });
  } };
  for (const d of RUNTIME_ASSET_DIRS) walk(d, d);
  return files.sort((a, b) => a.rel.localeCompare(b.rel));
}

export function packageWeb({ root, buildDir, outDir, withAssets, isStatic, packager }) {
  rmSync(outDir, { recursive: true, force: true });
  mkdirSync(outDir, { recursive: true });
  copyFileSync(`${buildDir}/obh.html`, `${outDir}/index.html`);
  for (const f of ['obh.js', 'obh.wasm']) copyFileSync(`${buildDir}/${f}`, `${outDir}/${f}`);
  emitLicenses(outDir);
  const scripts = [], fonts = [];   // assets.json always exists; an empty scripts list means the page shows its import screen
  const fontArg = ['--preload', `${root}/data/fonts/ComicRelief-Regular.ttf@/fonts/ComicRelief-Regular.ttf`];
  if (withAssets) {
    chunk(listAssets(root), CHUNK_MB * 1024 * 1024).forEach((files, i) => {
      const data = `obh-assets-${i}.data`, js = `obh-assets-${i}.js`;
      const r = spawnSync(packager, [`${outDir}/${data}`, ...files.flatMap(f => ['--preload', `${f.src}@/assets/${f.rel}`]), ...(i === 0 ? fontArg : []), `--js-output=${outDir}/${js}`, '--no-node'], { stdio: 'inherit' });
      if (r.status !== 0) throw new Error('file_packager failed');
      scripts.push(js);
    });
  } else {
    const r = spawnSync(packager, [`${outDir}/obh-fonts.data`, ...fontArg, `--js-output=${outDir}/obh-fonts.js`, '--no-node'], { stdio: 'inherit' });
    if (r.status !== 0) throw new Error('file_packager failed');
    fonts.push('obh-fonts.js');
  }
  writeFileSync(`${outDir}/assets.json`, JSON.stringify({ scripts, fonts }));
  if (isStatic) {
    writeFileSync(`${outDir}/.nojekyll`, '');
    writeFileSync(`${outDir}/index.html`, readFileSync(`${outDir}/index.html`, 'utf8').replace('</head>', '<meta name="obh-sw" content="1"></head>'));
    const files = ['./', ...readdirSync(outDir).filter(f => f !== 'sw.js' && !f.startsWith('.'))];
    writeFileSync(`${outDir}/sw.js`, readFileSync(`${root}/web/sw.js`, 'utf8').replace('__VERSION__', Date.now().toString(36)).replace('__FILES__', JSON.stringify(files)));
  }
  console.log(`web: wrote ${outDir}${withAssets ? '' : ' (no assets: import screen)'}`);
}
