#!/usr/bin/env node
// Walk out/assets and print TSV: path,size,ext,sha256,file(1),first16hex.
// Usage: node scripts/re/inventory.mjs [root]
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import path from 'node:path';
import { walkFiles } from './util.mjs';

const root = process.argv[2] || 'out/assets';
console.log('path\tsize\text\tsha256\tfile\thead16');
for (const p of walkFiles(root)) {
  const b = readFileSync(p);
  const ft = spawnSync('file', ['-b', p], { encoding: 'utf8' }).stdout.trim();
  console.log([path.relative(root, p), b.length, path.extname(p).toLowerCase(),
    createHash('sha256').update(b).digest('hex'), ft, b.subarray(0, 16).toString('hex')].join('\t'));
}
