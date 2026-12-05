// Hand-run micro-benchmark of the WASM build under Node (SIFT, L2).
//   node web/bench_wasm.mjs [dist/lattice.js | dist/lattice_simd.js ...]
// Env: SIFT_DIR (default data/sift), N (default 100000), NQ (default 1000), RUNS (default 3).
// Prints a markdown table. Recall@10 is measured against the WASM Flat index.
import { readFileSync, existsSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Lattice } from './lattice.js';

const root = fileURLToPath(new URL('..', import.meta.url));
const siftDir = process.env.SIFT_DIR || join(root, 'data/sift');
const N = Number(process.env.N || 100000), NQ = Number(process.env.NQ || 1000), RUNS = Number(process.env.RUNS || 3);
const K = 10;

function readFvecs(path, rows) {
  const buf = readFileSync(path);
  const dim = buf.readInt32LE(0);
  const stride = 4 + dim * 4;
  rows = Math.min(rows, Math.floor(buf.length / stride));
  const out = new Float32Array(rows * dim);
  for (let i = 0; i < rows; i++) {
    for (let d = 0; d < dim; d++) out[i * dim + d] = buf.readFloatLE(i * stride + 4 + d * 4);
  }
  return { dim, rows, data: out };
}
const basePath = join(siftDir, 'sift_base.fvecs'), queryPath = join(siftDir, 'sift_query.fvecs');
if (!existsSync(basePath) || !existsSync(queryPath)) { console.error(`SIFT not found in ${siftDir} (scripts/get_sift.sh)`); process.exit(2); }
const base = readFvecs(basePath, N), qs = readFvecs(queryPath, NQ);
const dim = base.dim;
const ids = Array.from({ length: base.rows }, (_, i) => String(i));
const q = (i) => qs.data.subarray(i * dim, (i + 1) * dim);

const median = (a) => [...a].sort((x, y) => x - y)[Math.floor(a.length / 2)];
function timedPass(ix, opts) {
  const res = new Array(qs.rows);
  const t = performance.now();
  for (let i = 0; i < qs.rows; i++) res[i] = ix.search(q(i), K, opts);
  return { ms: performance.now() - t, res };
}
function measure(ix, opts) {
  timedPass(ix, opts); // warm-up
  const runs = Array.from({ length: RUNS }, () => timedPass(ix, opts));
  const ms = median(runs.map((r) => r.ms));
  return { qps: (qs.rows / ms) * 1000, res: runs[0].res };
}

const glues = process.argv.slice(2);
if (!glues.length) glues.push('./dist/lattice.js');
console.log(`SIFT n=${base.rows} dim=${dim} nq=${qs.rows} k=${K} L2, node ${process.version}, median of ${RUNS} passes after 1 warm-up\n`);
console.log('| build | index | ef_search | recall@10 | QPS | build s |');
console.log('|---|---|---|---|---|---|');
for (const glue of glues) {
  const lattice = await Lattice.load(glue);
  const name = glue.replace(/^.*\//, '');
  let t = performance.now();
  const flat = lattice.createIndex({ dim, metric: 'l2', index: 'flat' });
  flat.addBatch(ids, base.data);
  const flatBuild = (performance.now() - t) / 1000;
  const f = measure(flat);
  const truth = f.res.map((r) => new Set(r.map((h) => h.id)));
  console.log(`| ${name} | flat | - | 1.0000 | ${f.qps.toFixed(1)} | ${flatBuild.toFixed(2)} |`);
  flat.dispose();
  // truth needs the flat index only for ids; keep results

  t = performance.now();
  const hnsw = lattice.createIndex({ dim, metric: 'l2', index: 'hnsw', M: 16, efConstruction: 200, seed: 42 });
  hnsw.addBatch(ids, base.data);
  const hBuild = (performance.now() - t) / 1000;
  for (const ef of [50, 100]) {
    const m = measure(hnsw, { efSearch: ef });
    let hit = 0;
    m.res.forEach((r, i) => { hit += r.filter((h) => truth[i].has(h.id)).length; });
    console.log(`| ${name} | hnsw M=16 efC=200 | ${ef} | ${(hit / (qs.rows * K)).toFixed(4)} | ${m.qps.toFixed(1)} | ${hBuild.toFixed(2)} |`);
  }
  hnsw.dispose();
}
