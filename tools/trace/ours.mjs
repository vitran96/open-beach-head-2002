#!/usr/bin/env node
// Record per-tick state & rng from our port (out/build/obh) via --control (FT-08/30/31).
import path from 'node:path';
import { createHash } from 'node:crypto';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { launch } from '../../scripts/ctl-client.mjs';
import { randPerTick } from './metrics/rand.mjs';

// Which level file a side loads: path + sha256 of its text (L9/VL-03). Both sides must report the same sha.
export function levelHeader(dir, level) {
  const file = path.resolve(dir, `Level_${level}`);
  return { level, file, sha256: createHash('sha256').update(readFileSync(file)).digest('hex') };
}

export async function recordOurs({ level, seed = 1, ticks = 300, assetDir = 'out/wine/game/BH2Game', outDir }) {
  const header = levelHeader(assetDir, level);   // read before launch: this is the text the game loads from BH_ASSET_DIR
  const prevAsset = process.env.BH_ASSET_DIR;
  process.env.BH_ASSET_DIR = path.resolve(assetDir);
  const tag = `ours-${process.pid}-${Date.now()}`;
  const g = await launch({ level, seed, sock: `out/ctl/${tag}.sock`, logFile: `out/trace/${tag}.log` });
  if (prevAsset === undefined) delete process.env.BH_ASSET_DIR;
  else process.env.BH_ASSET_DIR = prevAsset;

  const trace = [];
  try {
    await g.call('hello');
    await g.call('pause', { on: true });
    await g.call('seed', { seed });
    await g.call('level', { n: level });
    for (let t = 0; t < ticks; t++) {
      if (t > 0) await g.call('step', { n: 1 });   /* t=0 matches BH2.exe pre-0x4050F1 snapshot */
      const st = await g.call('state');
      trace.push({ tick: st.tick, rng: st.rng >>> 0, entities: st.entities ?? [] });
      if (t === 1) header.t1 = { daytime: st.daytime, spotlight: st.spotlight, enemy: st.enemy, enemy_total: st.enemy_total };
    }
    await g.call('quit').catch(() => {});
  } finally {
    g.close();
    g.kill();
  }
  const rand = randPerTick(trace.map((x) => x.rng));
  if (outDir) {   // header beside the trace
    mkdirSync(outDir, { recursive: true });
    writeFileSync(path.join(outDir, 'ours.json'), JSON.stringify({ header, seed, rng: trace.map((x) => x.rng) }));
  }
  return { level, seed, ticks: trace.length, trace, rand, header };
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const level = Number(process.argv[2] ?? 1), seed = Number(process.argv[3] ?? 1), ticks = Number(process.argv[4] ?? 60);
  const out = await recordOurs({ level, seed, ticks });
  console.log(JSON.stringify({ level: out.level, seed: out.seed, ticks: out.ticks, sample: out.rand.slice(0, 10) }, null, 2));
}
