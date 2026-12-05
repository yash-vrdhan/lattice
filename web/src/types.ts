export type MetricType = 'cosine' | 'euclidean' | 'dot_product';

export type Metadata = Record<string, string>;

export interface Document {
  id: string;
  embedding: number[] | Float32Array;
  metadata?: Metadata;
}

export interface SearchResult {
  id: string;
  score: number;
  metadata: Metadata;
}

export interface SearchOptions {
  topK?: number;
  filter?: Metadata;
}

export interface CollectionOptions {
  dimension?: number;
  metric?: MetricType;
}

export interface LatticeInitOptions {
  wasmBinary?: ArrayBuffer | Uint8Array;
  locateFile?: (path: string, prefix: string) => string;
}

export interface StorageAdapter {
  save(key: string, data: Uint8Array): Promise<void>;
  load(key: string): Promise<Uint8Array | null>;
  delete(key: string): Promise<boolean>;
  listKeys(): Promise<string[]>;
}
