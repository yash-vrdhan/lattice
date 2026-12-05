import {
  CollectionOptions,
  Document,
  LatticeInitOptions,
  Metadata,
  MetricType,
  SearchOptions,
  SearchResult,
  StorageAdapter,
} from './types';
import { IndexedDBStorageAdapter } from './storage/indexeddb';
import { OPFSStorageAdapter } from './storage/opfs';

export * from './types';
export * from './storage/indexeddb';
export * from './storage/opfs';

// Helper: compute distance metrics in JS
function cosineSimilarity(a: ArrayLike<number>, b: ArrayLike<number>): number {
  let dot = 0;
  let normA = 0;
  let normB = 0;
  for (let i = 0; i < a.length; ++i) {
    dot += a[i] * b[i];
    normA += a[i] * a[i];
    normB += b[i] * b[i];
  }
  if (normA === 0 || normB === 0) return 0;
  return dot / (Math.sqrt(normA) * Math.sqrt(normB));
}

function euclideanDistance(a: ArrayLike<number>, b: ArrayLike<number>): number {
  let sum = 0;
  for (let i = 0; i < a.length; ++i) {
    const diff = a[i] - b[i];
    sum += diff * diff;
  }
  return Math.sqrt(sum);
}

function dotProduct(a: ArrayLike<number>, b: ArrayLike<number>): number {
  let sum = 0;
  for (let i = 0; i < a.length; ++i) {
    sum += a[i] * b[i];
  }
  return sum;
}

// Binary serialization / deserialization helpers matching C++ LATC and LATD format
export class BinarySerializer {
  static serializeCollection(docs: Document[]): Uint8Array {
    // Calculate total buffer size
    const encoder = new TextEncoder();
    let totalSize = 12; // Magic (4) + Version (4) + Count (4)

    const encodedDocs: Array<{
      idBytes: Uint8Array;
      embedding: Float32Array;
      metaEntries: Array<{ kBytes: Uint8Array; vBytes: Uint8Array }>;
    }> = [];

    for (const doc of docs) {
      const idBytes = encoder.encode(doc.id);
      const emb = doc.embedding instanceof Float32Array ? doc.embedding : new Float32Array(doc.embedding);
      const metaEntries: Array<{ kBytes: Uint8Array; vBytes: Uint8Array }> = [];

      totalSize += 4 + idBytes.length; // id len + bytes
      totalSize += 4 + emb.length * 4; // dim + floats
      totalSize += 4; // meta count

      if (doc.metadata) {
        for (const [k, v] of Object.entries(doc.metadata)) {
          const kBytes = encoder.encode(k);
          const vBytes = encoder.encode(v);
          metaEntries.push({ kBytes, vBytes });
          totalSize += 4 + kBytes.length + 4 + vBytes.length;
        }
      }

      encodedDocs.push({ idBytes, embedding: emb, metaEntries });
    }

    const buffer = new Uint8Array(totalSize);
    const view = new DataView(buffer.buffer);
    let offset = 0;

    // Magic "LATC"
    buffer[offset++] = 0x4c;
    buffer[offset++] = 0x41;
    buffer[offset++] = 0x54;
    buffer[offset++] = 0x43;

    // Version 1
    view.setUint32(offset, 1, true);
    offset += 4;

    // Doc count
    view.setUint32(offset, docs.length, true);
    offset += 4;

    for (const enc of encodedDocs) {
      // id
      view.setUint32(offset, enc.idBytes.length, true);
      offset += 4;
      buffer.set(enc.idBytes, offset);
      offset += enc.idBytes.length;

      // dim & embedding
      view.setUint32(offset, enc.embedding.length, true);
      offset += 4;
      new Uint8Array(buffer.buffer, offset, enc.embedding.length * 4).set(
        new Uint8Array(enc.embedding.buffer, enc.embedding.byteOffset, enc.embedding.byteLength)
      );
      offset += enc.embedding.length * 4;

      // metadata
      view.setUint32(offset, enc.metaEntries.length, true);
      offset += 4;
      for (const entry of enc.metaEntries) {
        view.setUint32(offset, entry.kBytes.length, true);
        offset += 4;
        buffer.set(entry.kBytes, offset);
        offset += entry.kBytes.length;

        view.setUint32(offset, entry.vBytes.length, true);
        offset += 4;
        buffer.set(entry.vBytes, offset);
        offset += entry.vBytes.length;
      }
    }

    return buffer;
  }

  static deserializeCollection(buffer: Uint8Array): Document[] {
    if (buffer.length < 12) throw new Error('Truncated collection binary file');
    const decoder = new TextDecoder();
    const view = new DataView(buffer.buffer, buffer.byteOffset, buffer.byteLength);

    const magic = String.fromCharCode(buffer[0], buffer[1], buffer[2], buffer[3]);
    if (magic !== 'LATC') throw new Error(`Invalid magic header: ${magic}`);

    const version = view.getUint32(4, true);
    if (version !== 1) throw new Error(`Unsupported version: ${version}`);

    const count = view.getUint32(8, true);
    let offset = 12;

    const docs: Document[] = [];
    for (let i = 0; i < count; ++i) {
      const idLen = view.getUint32(offset, true);
      offset += 4;
      const id = decoder.decode(buffer.subarray(offset, offset + idLen));
      offset += idLen;

      const dim = view.getUint32(offset, true);
      offset += 4;
      const embBuffer = buffer.buffer.slice(buffer.byteOffset + offset, buffer.byteOffset + offset + dim * 4);
      const embedding = new Float32Array(embBuffer);
      offset += dim * 4;

      const metaCount = view.getUint32(offset, true);
      offset += 4;
      const metadata: Metadata = {};
      for (let m = 0; m < metaCount; ++m) {
        const kLen = view.getUint32(offset, true);
        offset += 4;
        const key = decoder.decode(buffer.subarray(offset, offset + kLen));
        offset += kLen;

        const vLen = view.getUint32(offset, true);
        offset += 4;
        const val = decoder.decode(buffer.subarray(offset, offset + vLen));
        offset += vLen;

        metadata[key] = val;
      }

      docs.push({ id, embedding: Array.from(embedding), metadata });
    }

    return docs;
  }

  static serializeDatabase(collections: Map<string, { col: Collection; metric: MetricType }>): Uint8Array {
    const encoder = new TextEncoder();
    let totalSize = 12; // LATD + version + count

    const entries: Array<{
      nameBytes: Uint8Array;
      metricVal: number;
      colBytes: Uint8Array;
    }> = [];

    const metricMap: Record<MetricType, number> = {
      cosine: 0,
      euclidean: 1,
      dot_product: 2,
    };

    for (const [name, entry] of collections.entries()) {
      const nameBytes = encoder.encode(name);
      const metricVal = metricMap[entry.metric] ?? 0;
      const colBytes = entry.col.serialize();

      totalSize += 4 + nameBytes.length + 4 + 4 + colBytes.length;
      entries.push({ nameBytes, metricVal, colBytes });
    }

    const buffer = new Uint8Array(totalSize);
    const view = new DataView(buffer.buffer);
    let offset = 0;

    // "LATD"
    buffer[offset++] = 0x4c;
    buffer[offset++] = 0x41;
    buffer[offset++] = 0x54;
    buffer[offset++] = 0x44;

    view.setUint32(offset, 1, true);
    offset += 4;

    view.setUint32(offset, entries.length, true);
    offset += 4;

    for (const entry of entries) {
      view.setUint32(offset, entry.nameBytes.length, true);
      offset += 4;
      buffer.set(entry.nameBytes, offset);
      offset += entry.nameBytes.length;

      view.setUint32(offset, entry.metricVal, true);
      offset += 4;

      view.setUint32(offset, entry.colBytes.length, true);
      offset += 4;
      buffer.set(entry.colBytes, offset);
      offset += entry.colBytes.length;
    }

    return buffer;
  }

  static deserializeDatabase(buffer: Uint8Array): Map<string, { docs: Document[]; metric: MetricType }> {
    if (buffer.length < 12) throw new Error('Truncated database binary file');
    const decoder = new TextDecoder();
    const view = new DataView(buffer.buffer, buffer.byteOffset, buffer.byteLength);

    const magic = String.fromCharCode(buffer[0], buffer[1], buffer[2], buffer[3]);
    if (magic !== 'LATD') throw new Error(`Invalid database magic: ${magic}`);

    const version = view.getUint32(4, true);
    if (version !== 1) throw new Error(`Unsupported database version: ${version}`);

    const count = view.getUint32(8, true);
    let offset = 12;

    const result = new Map<string, { docs: Document[]; metric: MetricType }>();
    const metricInvMap: MetricType[] = ['cosine', 'euclidean', 'dot_product'];

    for (let i = 0; i < count; ++i) {
      const nameLen = view.getUint32(offset, true);
      offset += 4;
      const name = decoder.decode(buffer.subarray(offset, offset + nameLen));
      offset += nameLen;

      const metricVal = view.getUint32(offset, true);
      offset += 4;
      const metric = metricInvMap[metricVal] ?? 'cosine';

      const colLen = view.getUint32(offset, true);
      offset += 4;
      const colSub = buffer.subarray(offset, offset + colLen);
      offset += colLen;

      const docs = colLen > 0 ? this.deserializeCollection(colSub) : [];
      result.set(name, { docs, metric });
    }

    return result;
  }
}

export class Collection {
  private docsMap: Map<string, Document> = new Map();
  private dim: number | null = null;
  private metricType: MetricType;
  private wasmCol: any = null;

  constructor(options: CollectionOptions = {}, wasmCol: any = null) {
    this.metricType = options.metric || 'cosine';
    this.dim = options.dimension || null;
    this.wasmCol = wasmCol;
  }

  insert(doc: Document): void {
    if (!doc.id) throw new Error('Document id cannot be empty');
    if (this.docsMap.has(doc.id)) throw new Error(`Document id already exists: ${doc.id}`);

    const embLen = doc.embedding.length;
    if (embLen === 0) throw new Error('Document embedding cannot be empty');

    if (this.dim === null) {
      this.dim = embLen;
    } else if (embLen !== this.dim) {
      throw new Error(`Embedding dimension mismatch: expected ${this.dim}, got ${embLen}`);
    }

    this.docsMap.set(doc.id, {
      id: doc.id,
      embedding: Array.isArray(doc.embedding) ? doc.embedding : Array.from(doc.embedding),
      metadata: { ...(doc.metadata || {}) },
    });

    if (this.wasmCol) {
      this.wasmCol.insert(doc.id, doc.embedding, doc.metadata || {});
    }
  }

  insertBatch(documents: Document[]): void {
    for (const doc of documents) {
      this.insert(doc);
    }
  }

  remove(id: string): boolean {
    const deleted = this.docsMap.delete(id);
    if (this.docsMap.size === 0) {
      this.dim = null;
    }
    if (this.wasmCol) {
      this.wasmCol.remove(id);
    }
    return deleted;
  }

  find(id: string): Document | null {
    const doc = this.docsMap.get(id);
    return doc ? { ...doc, metadata: { ...doc.metadata } } : null;
  }

  search(query: number[] | Float32Array, options: SearchOptions | number = 10): SearchResult[] {
    const topK = typeof options === 'number' ? options : options.topK ?? 10;
    const filter = typeof options === 'object' ? options.filter : undefined;

    if (this.dim !== null && query.length !== this.dim) {
      throw new Error(`Query embedding dimension mismatch: expected ${this.dim}, got ${query.length}`);
    }

    const results: SearchResult[] = [];

    for (const doc of this.docsMap.values()) {
      if (filter && !this.matchesFilter(doc.metadata || {}, filter)) {
        continue;
      }

      let score: number;
      if (this.metricType === 'euclidean') {
        score = euclideanDistance(doc.embedding, query);
      } else if (this.metricType === 'dot_product') {
        score = dotProduct(doc.embedding, query);
      } else {
        score = cosineSimilarity(doc.embedding, query);
      }

      results.push({
        id: doc.id,
        score,
        metadata: { ...(doc.metadata || {}) },
      });
    }

    const isSimilarity = this.metricType !== 'euclidean';
    results.sort((a, b) => (isSimilarity ? b.score - a.score : a.score - b.score));

    return results.slice(0, topK);
  }

  private matchesFilter(meta: Metadata, filter: Metadata): boolean {
    for (const [k, v] of Object.entries(filter)) {
      if (meta[k] !== v) return false;
    }
    return true;
  }

  serialize(): Uint8Array {
    const docs = Array.from(this.docsMap.values());
    return BinarySerializer.serializeCollection(docs);
  }

  deserialize(bytes: Uint8Array): void {
    const docs = BinarySerializer.deserializeCollection(bytes);
    this.docsMap.clear();
    this.dim = null;
    this.insertBatch(docs);
  }

  size(): number {
    return this.docsMap.size;
  }

  dimension(): number | null {
    return this.dim;
  }

  metric(): MetricType {
    return this.metricType;
  }
}

export class LatticeDB {
  private collections: Map<string, { col: Collection; metric: MetricType }> = new Map();
  private storageAdapter: StorageAdapter;
  private wasmModule: any = null;

  constructor(storageAdapter?: StorageAdapter, wasmModule?: any) {
    this.storageAdapter = storageAdapter || (typeof indexedDB !== 'undefined' ? new IndexedDBStorageAdapter() : null as any);
    this.wasmModule = wasmModule || null;
  }

  static async init(options: LatticeInitOptions = {}): Promise<LatticeDB> {
    let wasmModule = null;
    // Attempt to load Wasm if createLatticeModule is present globally or imported
    const globalAny = globalThis as any;
    if (typeof globalAny.createLatticeModule === 'function') {
      try {
        wasmModule = await globalAny.createLatticeModule(options);
      } catch (err) {
        console.warn('Lattice: WebAssembly module init failed, falling back to isomorphic engine:', err);
      }
    }

    const adapter = typeof indexedDB !== 'undefined' ? new IndexedDBStorageAdapter() : undefined;
    return new LatticeDB(adapter, wasmModule);
  }

  createCollection(name: string, options: CollectionOptions = {}): Collection {
    if (!name) throw new Error('Collection name cannot be empty');
    if (this.collections.has(name)) {
      throw new Error(`Collection already exists: ${name}`);
    }

    const metric = options.metric || 'cosine';
    const col = new Collection(options);
    this.collections.set(name, { col, metric });
    return col;
  }

  getCollection(name: string): Collection {
    const entry = this.collections.get(name);
    if (!entry) {
      throw new Error(`Collection not found: ${name}`);
    }
    return entry.col;
  }

  hasCollection(name: string): boolean {
    return this.collections.has(name);
  }

  dropCollection(name: string): boolean {
    return this.collections.delete(name);
  }

  listCollections(): string[] {
    return Array.from(this.collections.keys());
  }

  collectionCount(): number {
    return this.collections.size;
  }

  exportSnapshot(): Uint8Array {
    return BinarySerializer.serializeDatabase(this.collections);
  }

  importSnapshot(buffer: Uint8Array): void {
    const data = BinarySerializer.deserializeDatabase(buffer);
    this.collections.clear();
    for (const [name, entry] of data.entries()) {
      const col = new Collection({ metric: entry.metric });
      col.insertBatch(entry.docs);
      this.collections.set(name, { col, metric: entry.metric });
    }
  }

  async saveToIndexedDB(key: string = 'default_db'): Promise<void> {
    const adapter = this.storageAdapter || new IndexedDBStorageAdapter();
    const snapshot = this.exportSnapshot();
    await adapter.save(key, snapshot);
  }

  async loadFromIndexedDB(key: string = 'default_db'): Promise<boolean> {
    const adapter = this.storageAdapter || new IndexedDBStorageAdapter();
    const data = await adapter.load(key);
    if (!data) return false;
    this.importSnapshot(data);
    return true;
  }

  async saveToOPFS(key: string = 'default_db'): Promise<void> {
    const opfs = new OPFSStorageAdapter();
    const snapshot = this.exportSnapshot();
    await opfs.save(key, snapshot);
  }

  async loadFromOPFS(key: string = 'default_db'): Promise<boolean> {
    const opfs = new OPFSStorageAdapter();
    const data = await opfs.load(key);
    if (!data) return false;
    this.importSnapshot(data);
    return true;
  }
}
