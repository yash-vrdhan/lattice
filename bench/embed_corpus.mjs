#!/usr/bin/env node
// Embeds web/corpus/* with the SAME chunker and model as the browser demo and
// writes real-text benchmark data:
//   data/text/base.fvecs   - every chunk NOT held out
//   data/text/query.fvecs  - held-out chunks (every 10th chunk, ~10%)
// Queries are held-out corpus chunks (not hand-written questions), so each
// query's nearest neighbours are genuine in-distribution text vectors.
//
// fvecs: per vector, int32 dim then dim float32, little-endian.
//
// Setup (do not commit node_modules or a lockfile):
//   npm i --no-save --no-package-lock @huggingface/transformers@3.8.1
// Run from the repo root:
//   node bench/embed_corpus.mjs
import { readdir, readFile, writeFile, mkdir } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { chunkText } from '../web/chunker.js';

const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const corpusDir = join(root, 'web', 'corpus');
const outDir = join(root, 'data', 'text');
const DIM = 384;
const BATCH = 16;
const HOLDOUT_EVERY = 10;

const { pipeline } = await import('@huggingface/transformers');

const names = (await readdir(corpusDir)).filter((n) => /\.(md|txt)$/i.test(n)).sort();
const chunks = [];
for (const name of names) {
  chunks.push(...chunkText(await readFile(join(corpusDir, name), 'utf8'), name));
}
console.log(`${chunks.length} chunks from ${names.length} files`);

const extractor = await pipeline('feature-extraction', 'Xenova/all-MiniLM-L6-v2');
const vecs = [];
for (let i = 0; i < chunks.length; i += BATCH) {
  const out = await extractor(chunks.slice(i, i + BATCH).map((c) => c.text), { pooling: 'mean', normalize: true });
  for (let j = 0; j < out.dims[0]; j++) vecs.push(out.data.slice(j * DIM, (j + 1) * DIM));
}

function fvecs(list) {
  const buf = Buffer.alloc(list.length * (4 + DIM * 4));
  let off = 0;
  for (const v of list) {
    buf.writeInt32LE(DIM, off); off += 4;
    for (let k = 0; k < DIM; k++) { buf.writeFloatLE(v[k], off); off += 4; }
  }
  return buf;
}

const base = vecs.filter((_, i) => i % HOLDOUT_EVERY !== HOLDOUT_EVERY - 1);
const query = vecs.filter((_, i) => i % HOLDOUT_EVERY === HOLDOUT_EVERY - 1);
await mkdir(outDir, { recursive: true });
await writeFile(join(outDir, 'base.fvecs'), fvecs(base));
await writeFile(join(outDir, 'query.fvecs'), fvecs(query));
console.log(`wrote base.fvecs (${base.length}) and query.fvecs (${query.length}) to ${outDir}`);
