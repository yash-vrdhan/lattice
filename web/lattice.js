// Lattice WebAssembly wrapper. Plain ES module, no build step; works in the
// main thread, module Workers and Node.
//
//   const lattice = await Lattice.load();           // or Lattice.load(url)
//   const index = lattice.createIndex({ dim: 384, metric: 'cosine', index: 'hnsw',
//                                       M: 16, efConstruction: 200, seed: 42 });
//   index.add(id, float32Array); index.addBatch(ids, flatFloat32Array);
//   index.search(float32Array, k, { efSearch }) // -> [{ id, score }]
//   index.size(); index.serialize(); index.deserialize(bytes); index.dispose();

const METRICS = { cosine: 0, l2: 1, euclidean: 1, dot: 2, dot_product: 2 };
const INDEXES = { flat: 0, hnsw: 1 };
const enc = new TextEncoder();
const dec = new TextDecoder();

class LatticeIndex {
  constructor(owner, handle, dim) {
    this._o = owner;
    this._h = handle;
    this.dim = dim;
  }

  _live() {
    if (!this._h) throw new Error('index has been disposed');
    return this._h;
  }

  add(id, vec) {
    const h = this._live();
    const { _m: m, _fn: fn } = this._o;
    const f32 = this._o._asFloats(vec, this.dim);
    const idBytes = enc.encode(String(id) + '\0');
    const idPtr = m._malloc(idBytes.length);
    const vPtr = m._malloc(f32.length * 4);
    try {
      m.HEAPU8.set(idBytes, idPtr);
      m.HEAPF32.set(f32, vPtr >> 2);
      if (fn.add(h, idPtr, vPtr) < 0) this._o._throw('add');
    } finally {
      m._free(idPtr);
      m._free(vPtr);
    }
  }

  addBatch(ids, flat) {
    const h = this._live();
    const { _m: m, _fn: fn } = this._o;
    const n = ids.length;
    if (n === 0) return 0;
    const f32 = this._o._asFloats(flat, n * this.dim);
    const idBytes = enc.encode(ids.map((s) => String(s)).join('\0') + '\0');
    const idPtr = m._malloc(idBytes.length);
    const vPtr = m._malloc(f32.length * 4);
    try {
      m.HEAPU8.set(idBytes, idPtr);
      m.HEAPF32.set(f32, vPtr >> 2);
      const r = fn.addBatch(h, n, idPtr, vPtr);
      if (r < 0) this._o._throw('addBatch');
      return r;
    } finally {
      m._free(idPtr);
      m._free(vPtr);
    }
  }

  search(query, k, opts = {}) {
    const h = this._live();
    const { _m: m, _fn: fn } = this._o;
    const q = this._o._asFloats(query, this.dim);
    const kk = Math.max(1, k | 0);
    const ef = opts.efSearch ? opts.efSearch | 0 : 0;
    let cap = Math.max(256, kk * 64);
    const qPtr = m._malloc(q.length * 4);
    const sPtr = m._malloc(kk * 4);
    let idPtr = 0;
    try {
      m.HEAPF32.set(q, qPtr >> 2);
      for (;;) {
        idPtr = m._malloc(cap);
        const n = fn.search(h, qPtr, kk, ef, idPtr, cap, sPtr);
        if (n >= 0) {
          const bytes = m.HEAPU8; // re-read: memory may have grown
          const scores = m.HEAPF32.slice(sPtr >> 2, (sPtr >> 2) + n);
          const out = new Array(n);
          let p = idPtr;
          for (let i = 0; i < n; i++) {
            let e = p;
            while (bytes[e] !== 0) e++;
            out[i] = { id: dec.decode(bytes.subarray(p, e)), score: scores[i] };
            p = e + 1;
          }
          return out;
        }
        if (!/buffer too small/.test(this._o._lastError())) this._o._throw('search');
        m._free(idPtr);
        idPtr = 0;
        cap *= 4;
      }
    } finally {
      if (idPtr) m._free(idPtr);
      m._free(qPtr);
      m._free(sPtr);
    }
  }

  size() {
    return this._o._fn.size(this._live());
  }

  serialize() {
    const h = this._live();
    const { _m: m, _fn: fn } = this._o;
    const outPtr = m._malloc(4);
    try {
      m.HEAP32[outPtr >> 2] = 0;
      const len = fn.serialize(h, outPtr);
      if (len < 0) this._o._throw('serialize');
      const dataPtr = m.HEAP32[outPtr >> 2] >>> 0;
      const bytes = m.HEAPU8.slice(dataPtr, dataPtr + len); // copy out of the heap
      m._lattice_free(dataPtr);
      return bytes;
    } finally {
      m._free(outPtr);
    }
  }

  deserialize(bytes) {
    const h = this._live();
    const { _m: m, _fn: fn } = this._o;
    const ptr = m._malloc(bytes.length || 1);
    try {
      m.HEAPU8.set(bytes, ptr);
      if (fn.deserialize(h, ptr, bytes.length) < 0) this._o._throw('deserialize');
      this.dim = fn.dim(h);
    } finally {
      m._free(ptr);
    }
  }

  dispose() {
    if (this._h) {
      this._o._fn.destroy(this._h);
      this._h = 0;
    }
  }
}

export class Lattice {
  constructor(module) {
    this._m = module;
    this._fn = {
      create: module._lattice_create,
      destroy: module._lattice_destroy,
      add: module._lattice_add,
      addBatch: module._lattice_add_batch,
      search: module._lattice_search,
      size: module._lattice_size,
      dim: module._lattice_dim,
      serialize: module._lattice_serialize,
      deserialize: module._lattice_deserialize,
    };
  }

  // url: location of the Emscripten glue (default ./dist/lattice.js next to this
  // file). The .wasm is resolved next to the glue by Emscripten.
  static async load(url) {
    const glue = url ? new URL(url, import.meta.url) : new URL('./dist/lattice.js', import.meta.url);
    const { default: createLatticeModule } = await import(glue.href);
    const module = await createLatticeModule();
    return new Lattice(module);
  }

  get isShim() { return false; }

  createIndex({ dim, metric = 'cosine', index = 'flat', M = 16, efConstruction = 200, seed = 42 } = {}) {
    if (!(metric in METRICS)) throw new Error(`unknown metric: ${metric}`);
    if (!(index in INDEXES)) throw new Error(`unknown index type: ${index}`);
    const h = this._fn.create(dim | 0, METRICS[metric], INDEXES[index], M | 0, efConstruction | 0, seed | 0);
    if (!h) this._throw('createIndex');
    return new LatticeIndex(this, h, dim | 0);
  }

  _lastError() {
    return this._m.UTF8ToString(this._m._lattice_last_error());
  }

  _throw(what) {
    throw new Error(`lattice ${what}: ${this._lastError()}`);
  }

  _asFloats(v, expected) {
    const f = v instanceof Float32Array ? v : Float32Array.from(v);
    if (f.length !== expected) throw new Error(`expected ${expected} floats, got ${f.length}`);
    return f;
  }
}
