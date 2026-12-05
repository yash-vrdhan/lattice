// TEMPORARY DEVELOPMENT SHIM -- NOT the real Lattice engine.
// Pure-JS brute-force search that implements the same contract as the WASM
// wrapper so the demo UI can be tested before T10 lands. Both 'flat' and 'hnsw'
// are exact brute force here, so recall@5 will always read 100%.
// Delete once web/lattice.js points at the real wrapper.

class ShimIndex {
  constructor(opts) {
    this.dim = opts.dim;
    this.metric = opts.metric || 'cosine';
    this.kind = opts.index || 'flat';
    this.ids = [];
    this.vecs = []; // Float32Array each, normalized for cosine
  }
  _norm(v) {
    if (this.metric !== 'cosine') return Float32Array.from(v);
    let n = 0;
    for (let i = 0; i < v.length; i++) n += v[i] * v[i];
    n = Math.sqrt(n) || 1;
    const o = new Float32Array(v.length);
    for (let i = 0; i < v.length; i++) o[i] = v[i] / n;
    return o;
  }
  add(id, vec) {
    if (vec.length !== this.dim) throw new Error('dimension mismatch');
    this.ids.push(String(id));
    this.vecs.push(this._norm(vec));
  }
  addBatch(ids, flat) {
    for (let i = 0; i < ids.length; i++) this.add(ids[i], flat.subarray(i * this.dim, (i + 1) * this.dim));
  }
  search(query, k /* , opts */) {
    const q = this._norm(query);
    const out = [];
    for (let i = 0; i < this.vecs.length; i++) {
      const v = this.vecs[i];
      let s = 0;
      for (let j = 0; j < this.dim; j++) s += q[j] * v[j];
      out.push({ id: this.ids[i], score: s });
    }
    out.sort((a, b) => b.score - a.score);
    return out.slice(0, k);
  }
  size() { return this.ids.length; }
  serialize() {
    const head = new TextEncoder().encode(JSON.stringify({ dim: this.dim, ids: this.ids }));
    const body = new Uint8Array(this.vecs.length * this.dim * 4);
    const f = new Float32Array(body.buffer);
    this.vecs.forEach((v, i) => f.set(v, i * this.dim));
    const out = new Uint8Array(4 + head.length + body.length);
    new DataView(out.buffer).setUint32(0, head.length, true);
    out.set(head, 4);
    out.set(body, 4 + head.length);
    return out;
  }
  deserialize(bytes) {
    const hl = new DataView(bytes.buffer, bytes.byteOffset).getUint32(0, true);
    const meta = JSON.parse(new TextDecoder().decode(bytes.subarray(4, 4 + hl)));
    const body = bytes.slice(4 + hl); // copy -> aligned
    const f = new Float32Array(body.buffer, 0, meta.ids.length * meta.dim);
    this.dim = meta.dim;
    this.ids = meta.ids;
    this.vecs = meta.ids.map((_, i) => f.slice(i * meta.dim, (i + 1) * meta.dim));
  }
  dispose() { this.ids = []; this.vecs = []; }
}

export class Lattice {
  static async load(/* wasmUrl */) { return new Lattice(); }
  createIndex(opts) { return new ShimIndex(opts); }
  get isShim() { return true; }
}
