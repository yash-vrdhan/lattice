// Module worker: owns the embedder (Transformers.js) and the Lattice indexes.
// The main thread only does UI. All timings use performance.now() here.
import { pipeline } from 'https://cdn.jsdelivr.net/npm/@huggingface/transformers@3.8.1/+esm';
import { Lattice } from './lattice.js';
import { chunkText } from './chunker.js';

const MODEL = 'Xenova/all-MiniLM-L6-v2';
const DIM = 384;
const BATCH = 16;

let extractor = null;
let lattice = null;
let flat = null;
let hnsw = null;
let chunks = []; // {source, index, text}; array position == index id
let realVecs = null; // Float32Array of the real chunk embeddings (kept for scale-test resets)
let synthetic = 0;   // number of synthetic distractor vectors currently in the indexes
const SYN = 'synthetic-';
const MIN_MS = 20, MIN_REPS = 5, MAX_REPS = 2000;

const post = (type, data = {}) => self.postMessage({ type, ...data });

async function embed(texts) {
  const out = await extractor(texts, { pooling: 'mean', normalize: true });
  return out.data; // Float32Array, texts.length * DIM
}

function newIndexes() {
  flat?.dispose();
  hnsw?.dispose();
  flat = lattice.createIndex({ dim: DIM, metric: 'cosine', index: 'flat' });
  hnsw = lattice.createIndex({ dim: DIM, metric: 'cosine', index: 'hnsw', M: 16, efConstruction: 200, seed: 42 });
}

async function init() {
  post('status', { text: 'Loading Lattice…' });
  lattice = await Lattice.load();
  post('status', { text: 'Downloading embedding model (first visit only)…' });
  const files = new Map();
  extractor = await pipeline('feature-extraction', MODEL, {
    progress_callback: (p) => {
      if (p.status === 'progress' && p.file) {
        files.set(p.file, { loaded: p.loaded, total: p.total });
        let l = 0, t = 0;
        for (const f of files.values()) { l += f.loaded; t += f.total; }
        post('model-progress', { loaded: l, total: t });
      }
    },
  });
  post('ready');
}

async function build(files) {
  chunks = [];
  for (const f of files) chunks.push(...chunkText(f.text, f.name));
  chunks.forEach((c, i) => { c.id = String(i); });
  if (!chunks.length) { post('built', { count: 0, embedMs: 0, flatMs: 0, hnswMs: 0 }); return; }

  const all = new Float32Array(chunks.length * DIM);
  const t0 = performance.now();
  for (let i = 0; i < chunks.length; i += BATCH) {
    const batch = chunks.slice(i, i + BATCH).map((c) => c.text);
    all.set(await embed(batch), i * DIM);
    post('embed-progress', { done: Math.min(i + BATCH, chunks.length), total: chunks.length });
  }
  const embedMs = performance.now() - t0;

  newIndexes();
  realVecs = all;
  synthetic = 0;
  const ids = chunks.map((c) => c.id);
  let t = performance.now();
  flat.addBatch(ids, all);
  const flatMs = performance.now() - t;
  t = performance.now();
  hnsw.addBatch(ids, all);
  const hnswMs = performance.now() - t;
  post('built', { count: chunks.length, embedMs, flatMs, hnswMs });
}

// Browsers clamp performance.now(), and a tiny corpus searches in microseconds,
// so repeat the same query until >= MIN_MS has elapsed (MIN_REPS..MAX_REPS runs)
// and report the mean per query.
function timed(fn) {
  const result = fn();
  let reps = 0;
  const t0 = performance.now();
  let elapsed = 0;
  do {
    fn();
    reps++;
    elapsed = performance.now() - t0;
  } while ((elapsed < MIN_MS || reps < MIN_REPS) && reps < MAX_REPS);
  return { result, ms: elapsed / reps, reps };
}

function hits(res) {
  return res.map((r) => {
    if (r.id.startsWith(SYN)) return { id: r.id, score: r.score, synthetic: true };
    const c = chunks[Number(r.id)];
    return { id: r.id, score: r.score, source: c.source, index: c.index, text: c.text };
  });
}

async function search({ query, mode, k, efSearch }) {
  if (!flat || !chunks.length) { post('error', { text: 'Index is empty.' }); return; }
  let t = performance.now();
  const q = await embed([query]);
  const embedMs = performance.now() - t;
  const out = { embedMs, synthetic };
  if (mode === 'flat' || mode === 'compare') {
    const r = timed(() => flat.search(q, k));
    out.flatMs = r.ms;
    out.flatReps = r.reps;
    out.flat = hits(r.result);
  }
  if (mode === 'hnsw' || mode === 'compare') {
    const r = timed(() => hnsw.search(q, k, { efSearch }));
    out.hnswMs = r.ms;
    out.hnswReps = r.reps;
    out.hnsw = hits(r.result);
  }
  if (out.flat && out.hnsw) {
    const truth = new Set(out.flat.map((h) => h.id));
    out.recall = out.hnsw.filter((h) => truth.has(h.id)).length / Math.max(1, out.flat.length);
  }
  post('results', out);
}

// ---- scale test: random unit vectors as distractors ----
function mulberry32(a) {
  return () => {
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function randomUnitVectors(rng, count) {
  const out = new Float32Array(count * DIM);
  for (let i = 0; i < count; i++) {
    let norm = 0;
    for (let j = 0; j < DIM; j += 2) {
      const r = Math.sqrt(-2 * Math.log(1 - rng()));
      const a = 2 * Math.PI * rng();
      out[i * DIM + j] = r * Math.cos(a);
      out[i * DIM + j + 1] = r * Math.sin(a);
    }
    for (let j = 0; j < DIM; j++) norm += out[i * DIM + j] ** 2;
    norm = Math.sqrt(norm) || 1;
    for (let j = 0; j < DIM; j++) out[i * DIM + j] /= norm;
  }
  return out;
}

async function scale({ n }) {
  if (!flat || !realVecs || !chunks.length) { post('error', { text: 'Build the corpus first (a loaded saved index cannot be scaled).' }); return; }
  // Start from the real corpus only, so the result is exactly n distractors.
  newIndexes();
  const ids = chunks.map((c) => c.id);
  flat.addBatch(ids, realVecs);
  hnsw.addBatch(ids, realVecs);
  synthetic = 0;
  const rng = mulberry32(12345);
  const CHUNK = 1000;
  let flatMs = 0, hnswMs = 0;
  for (let done = 0; done < n; done += CHUNK) {
    const m = Math.min(CHUNK, n - done);
    const vecs = randomUnitVectors(rng, m);
    const sids = Array.from({ length: m }, (_, i) => SYN + (done + i));
    let t = performance.now();
    flat.addBatch(sids, vecs);
    flatMs += performance.now() - t;
    t = performance.now();
    hnsw.addBatch(sids, vecs);
    hnswMs += performance.now() - t;
    synthetic = done + m;
    post('scale-progress', { done: synthetic, total: n, flatMs, hnswMs });
    await new Promise((r) => setTimeout(r, 0)); // let the worker queue breathe
  }
  post('scaled', { n, total: chunks.length + n, flatMs, hnswMs });
}

// ---- optional persistence (IndexedDB holds serialize() bytes) ----
function idb() {
  return new Promise((res, rej) => {
    const r = indexedDB.open('lattice-demo', 1);
    r.onupgradeneeded = () => r.result.createObjectStore('kv');
    r.onsuccess = () => res(r.result);
    r.onerror = () => rej(r.error);
  });
}
async function kv(mode, fn) {
  const db = await idb();
  return new Promise((res, rej) => {
    const tx = db.transaction('kv', mode);
    const req = fn(tx.objectStore('kv'));
    tx.oncomplete = () => res(req?.result);
    tx.onerror = () => rej(tx.error);
  });
}
async function save() {
  if (!flat || !chunks.length) { post('error', { text: 'Nothing to save.' }); return; }
  const rec = { flat: flat.serialize(), hnsw: hnsw.serialize(), chunks, savedAt: Date.now() };
  await kv('readwrite', (s) => s.put(rec, 'index'));
  post('saved', { count: chunks.length });
}
async function load() {
  const rec = await kv('readonly', (s) => s.get('index'));
  if (!rec) { post('error', { text: 'No saved index found.' }); return; }
  const t = performance.now();
  newIndexes();
  flat.deserialize(rec.flat);
  hnsw.deserialize(rec.hnsw);
  chunks = rec.chunks;
  realVecs = null;
  synthetic = 0;
  post('built', { count: chunks.length, embedMs: 0, flatMs: 0, hnswMs: performance.now() - t, loaded: true });
}

self.onmessage = async (e) => {
  const m = e.data;
  try {
    if (m.type === 'init') await init();
    else if (m.type === 'build') await build(m.files);
    else if (m.type === 'search') await search(m);
    else if (m.type === 'scale') await scale(m);
    else if (m.type === 'save') await save();
    else if (m.type === 'load') await load();
  } catch (err) {
    post('error', { text: String(err?.message || err) });
  }
};
