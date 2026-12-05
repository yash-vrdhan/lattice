// Parity test: native Lattice (bench/wasm_parity) vs the WASM build, on a small
// deterministic clustered dataset. Exits non-zero on failure.
//   NATIVE_PARITY=build/rel/wasm_parity node web/test_wasm.mjs
import { execFileSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, rmSync, existsSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Lattice } from './lattice.js';

const N = 2000, NQ = 100, DIM = 32, K = 10, CLUSTERS = 20;
const root = fileURLToPath(new URL('..', import.meta.url));
const native = process.env.NATIVE_PARITY || join(root, 'build/rel/wasm_parity');
if (!existsSync(native)) { console.error(`native binary not found: ${native}`); process.exit(2); }

// Deterministic LCG (Numerical Recipes constants) -> uniform [0,1), gaussian-ish via sum of 4.
let state = 12345;
const rnd = () => { state = (Math.imul(state, 1664525) + 1013904223) >>> 0; return state / 4294967296; };
const gauss = () => (rnd() + rnd() + rnd() + rnd() - 2) * 1.7320508;
const centres = Array.from({ length: CLUSTERS }, () => Float32Array.from({ length: DIM }, () => rnd() * 2 - 1));
function sample(count) {
  const out = new Float32Array(count * DIM);
  for (let i = 0; i < count; i++) {
    const c = centres[Math.floor(rnd() * CLUSTERS)];
    for (let d = 0; d < DIM; d++) out[i * DIM + d] = c[d] + 0.3 * gauss();
  }
  return out;
}
const base = sample(N), queries = sample(NQ);

function fvecs(data, rows) {
  const buf = Buffer.alloc(rows * (4 + DIM * 4));
  for (let i = 0; i < rows; i++) {
    const o = i * (4 + DIM * 4);
    buf.writeInt32LE(DIM, o);
    for (let d = 0; d < DIM; d++) buf.writeFloatLE(data[i * DIM + d], o + 4 + d * 4);
  }
  return buf;
}
const tmp = mkdtempSync(join(tmpdir(), 'lattice-parity-'));
let failed = false;
const fail = (msg) => { console.error('FAIL: ' + msg); failed = true; };
try {
  writeFileSync(join(tmp, 'base.fvecs'), fvecs(base, N));
  writeFileSync(join(tmp, 'query.fvecs'), fvecs(queries, NQ));
  const nat = JSON.parse(execFileSync(native, [join(tmp, 'base.fvecs'), join(tmp, 'query.fvecs'), String(K)],
    { maxBuffer: 1 << 28 }).toString());

  const lattice = await Lattice.load();
  const ids = Array.from({ length: N }, (_, i) => String(i));
  const q = (i) => queries.subarray(i * DIM, (i + 1) * DIM);

  function build(opts) {
    const ix = lattice.createIndex({ dim: DIM, ...opts });
    ix.addBatch(ids, base);
    return ix;
  }
  const same = (a, b) => a.length === b.length && a.every((x, i) => x === b[i].id);

  function compare(name, ix, { tieTolerance }) {
    const ref = nat[name];
    let exact = 0, tieOk = 0, overlap = 0, bad = 0;
    for (let i = 0; i < NQ; i++) {
      const res = ix.search(q(i), K, { efSearch: 64 });
      const r = ref[i];
      if (same(r.ids, res)) { exact++; overlap += 1; continue; }
      const inter = r.ids.filter((x) => res.some((h) => h.id === x)).length;
      overlap += inter / K;
      if (tieTolerance !== null) {
        // differing ids are acceptable only as a tie swap: scores agree rank by rank
        const tie = res.length === r.ids.length &&
          res.every((h, j) => Math.abs(h.score - r.scores[j]) <= tieTolerance);
        if (tie) tieOk++; else bad++;
      }
    }
    return { exact, tieOk, bad, overlap: overlap / NQ };
  }

  const report = (name, r) => console.log(
    `${name.padEnd(12)} exact ${r.exact}/${NQ} (${(100 * r.exact / NQ).toFixed(1)}%)  tie-swaps ${r.tieOk}  mean overlap@${K} ${r.overlap.toFixed(4)}`);

  for (const [name, metric] of [['flat_cosine', 'cosine'], ['flat_l2', 'l2']]) {
    const ix = build({ metric, index: 'flat' });
    const r = compare(name, ix, { tieTolerance: 1e-6 });
    report(name, r);
    if (r.exact + r.tieOk !== NQ) fail(`${name}: ${NQ - r.exact - r.tieOk} queries differ beyond ties`);
    ix.dispose();
  }

  const hnswOpts = { metric: 'cosine', index: 'hnsw', M: 16, efConstruction: 200, seed: 42 };
  const hnsw = build(hnswOpts);
  const hr = compare('hnsw_cosine', hnsw, { tieTolerance: null });
  report('hnsw_cosine', hr);
  if (hr.overlap < 0.99) fail(`hnsw_cosine: mean overlap ${hr.overlap.toFixed(4)} < 0.99`);

  // serialize -> deserialize round trip gives identical results
  const bytes = hnsw.serialize();
  const copy = lattice.createIndex({ dim: DIM, ...hnswOpts });
  copy.deserialize(bytes);
  let rt = 0;
  for (let i = 0; i < NQ; i++) {
    const a = hnsw.search(q(i), K, { efSearch: 64 }), b = copy.search(q(i), K, { efSearch: 64 });
    if (a.length === b.length && a.every((h, j) => h.id === b[j].id && h.score === b[j].score)) rt++;
  }
  console.log(`round trip   ${bytes.length} bytes, size ${copy.size()}, identical results ${rt}/${NQ}`);
  if (copy.size() !== N || rt !== NQ) fail('serialize/deserialize round trip mismatch');

  // errors surface as JS Errors
  let threw = false;
  try { hnsw.add('0', q(0)); } catch (e) { threw = /already exists/.test(e.message); }
  if (!threw) fail('duplicate id did not throw a descriptive Error');
  copy.dispose(); hnsw.dispose();
} finally {
  rmSync(tmp, { recursive: true, force: true });
}
if (failed) process.exit(1);
console.log('OK');
