# Lattice implementation plan

Companion to [SPEC.md](SPEC.md). The spec was written against the public repo
(2 commits). Commit `e77d3b8` added local work the spec did not know about:
a `DistanceMetric` interface (cosine, euclidean, dot product), exact-match
metadata filtering in `FlatSearch`, a multi-collection `Lattice` class with
buffer export (`LATD` format), embind bindings, a TS wrapper and a demo page.
This plan keeps that work and adapts the spec to it. Where they conflict, this
file wins.

## Machine

Apple M2, 8 GB RAM, macOS, Apple clang 21, CMake 4.3, Node 26. Benchmarks run
here, single-threaded, Release (`-O3 -DNDEBUG`). Never estimate a number.

## Core design (T4, T5, T7)

### Ownership

The search engine owns the vectors. `Collection` owns ids, metadata and an
`id -> slot` map. There is exactly one copy of each vector, stored contiguously
(row-major `std::vector<float>`) inside the engine.

```cpp
// include/lattice/search/search_engine.hpp
struct Hit { std::size_t slot; float score; };

using SlotFilter = std::function<bool(std::size_t slot)>;

class SearchEngine {
public:
    virtual ~SearchEngine() = default;
    virtual void add(std::size_t slot, const float* vec, std::size_t dim) = 0;   // slot == size()
    virtual std::vector<Hit> search(const float* q, std::size_t dim, std::size_t k,
                                    const SlotFilter* filter = nullptr) const = 0;
    virtual std::size_t size() const noexcept = 0;
    virtual const float* vector(std::size_t slot) const = 0;   // stored (possibly normalized) vector
    virtual void update(std::size_t slot, const float* vec, std::size_t dim);  // default: throws std::logic_error
    virtual void removeSwap(std::size_t slot);                 // move last slot into `slot`, shrink; default throws
    virtual void clear() = 0;
    virtual void reserve(std::size_t n, std::size_t dim) {}
};
```

Hits come back sorted best-first. Scores keep the existing semantics:
cosine and dot product are similarities (higher is better), euclidean is the
true L2 distance (lower is better, `sqrt` applied only to the k winners).

### Metrics and normalization

- Cosine: the collection normalizes every vector at insert and every query at
  search, so the engine scores with a plain dot product. Zero vectors are
  rejected with `std::invalid_argument`. `find()` returns the normalized
  embedding; document this in the README and architecture.md.
- Euclidean: raw vectors, squared-L2 kernel internally.
- Dot product: raw vectors, dot kernel. Flat only; HNSW throws
  `std::invalid_argument` for dot product (not a metric space).
- Kernels live in `include/lattice/distance/kernels.hpp` as inline functions on
  `const float*` (`dot`, `l2sq`, `normalize`), written so clang can
  auto-vectorize (4 accumulators). `DistanceMetric::compute(vector, vector)`
  stays for the public API and calls the kernels.

### Collection

```cpp
enum class IndexType { Flat, Hnsw };
struct HnswParams {
    std::size_t M = 16;              // M0 = 2*M
    std::size_t ef_construction = 200;
    std::size_t ef_search = 50;
    std::uint64_t seed = 42;
    bool heuristic = true;           // paper's neighbour-selection heuristic vs simple
};
struct IndexConfig { IndexType type = IndexType::Flat; HnswParams hnsw{}; };

Collection();
explicit Collection(std::shared_ptr<DistanceMetric> metric, IndexConfig config = {});
std::optional<Document> find(const std::string& id) const;   // was const Document* (T5)
void setEfSearch(std::size_t ef);                             // no-op for Flat
const IndexConfig& indexConfig() const noexcept;
```

- `insert`, `insertBatch`, `update`, `remove`, `search(query, k, filter)`,
  `save/load`, `serialize/deserialize` keep their signatures.
- `documents()` (returns `const std::vector<Document>&`) is removed; replace it
  with `std::vector<Document> documents() const` that materializes copies, or
  a `forEach` – pick one and update callers (`lattice.cpp`, bindings, tests).
- Search: engine returns `Hit`s; only the k winners get a `SearchResult`
  (id + metadata copy).
- Metadata filter: Collection builds a `SlotFilter` from the `Metadata` filter
  (exact-match AND, as today). Flat applies it inline. HNSW applies it when
  adding to the result set while still traversing non-matching nodes (the
  hnswlib approach), so recall degrades gracefully with selective filters.
- Remove/update: Flat supports both (`removeSwap` keeps storage dense; the
  collection fixes its `id -> slot` map). HNSW is insert-only:
  `remove` and an `update` that changes the embedding throw
  `std::logic_error("HNSW index is insert-only: ...")`. A metadata-only update
  is allowed.
- Persistence: vectors + metadata through `BinaryStorage` as today; `load` and
  `deserialize` rebuild the index (HNSW graph rebuilt by re-inserting in slot
  order, which is deterministic with the fixed seed). `Lattice` export stores
  each collection's metric and `IndexConfig`; bump the `LATD` version and keep
  reading the old version.

### Flat search (T5)

Score every slot with the kernel, keep a bounded heap of size k (min-heap for
similarities, max-heap for distances), then sort the k winners. No allocation
per document. Keep a tiny `bench/flat_micro.cpp` (or a mode of the bench
harness) that times the old vs new path on the same data for the AC; the old
implementation can be copied into the micro-benchmark as a reference.

### HNSW (T7)

`include/lattice/search/hnsw_search.hpp`, `src/search/hnsw_search.cpp`.

- Levels: `level = floor(-ln(U) * mL)`, `mL = 1/ln(M)`, `std::mt19937_64` with
  the configured seed. Max neighbours M on levels ≥ 1, M0 = 2M on level 0.
- Storage: vectors contiguous; level-0 links in one flat
  `std::vector<uint32_t>` of `n * (M0 + 1)` (count + ids); upper levels in a
  per-node `std::vector<std::vector<uint32_t>>` (few nodes have them).
- Search: greedy descent with ef=1 from the top level, then `searchLayer` at
  level 0 with `ef = max(ef_search, k)`. Candidates min-heap, results max-heap
  (by distance). Internally always work in "distance" space (for cosine,
  `1 - dot`), convert back to the public score at the end.
- Visited set: `std::vector<uint32_t>` tags with an epoch counter, reset only
  when the epoch wraps. Mutable scratch is fine because the engine is
  single-threaded; document that `search` is not thread-safe.
- Neighbour selection: `heuristic = false` picks the M closest; `heuristic =
  true` is Algorithm 4 of Malkov & Yashunin (keep a candidate only if it is
  closer to the base than to every already-selected neighbour), with
  `keepPrunedConnections = true` to fill up to M. Apply the same selection when
  shrinking an over-full neighbour list.
- Edge cases: empty index returns `{}`; k > n returns n results; dimension
  mismatch throws `std::invalid_argument`; dot-product metric throws.
- Optional memory accounting: `std::size_t memoryBytes() const` (vectors +
  links) for the benchmark's bytes-per-vector figure.

## Tests (T2)

Catch2 v3 via `FetchContent` (pin a release tag, e.g. `v3.7.1` or newer).
One test executable per area is fine; register with `catch_discover_tests`.
Port every existing `assert` file. Add `tests/hnsw_test.cpp` and
`tests/flat_vs_hnsw_test.cpp` in T7. CMake option `LATTICE_BUILD_TESTS`
(default ON when top-level), `LATTICE_WARNINGS` (adds
`-Wall -Wextra -Wpedantic`, default ON), `LATTICE_WERROR` (CI only),
`LATTICE_SANITIZE` (address,undefined). The Emscripten build must skip tests
and the bench.

## Benchmark harness (T6, T8)

`bench/lattice_bench.cpp` → target `lattice_bench` (option
`LATTICE_BUILD_BENCH`, default ON for native). It uses the engines directly
(`FlatSearch`, `HnswSearch`) for clean timings, plus the `Collection` path for
one sanity row.

Flags: `--dataset synthetic|fvecs`, `--base PATH --query PATH` (fvecs),
`--n`, `--dim`, `--nq` (default 1000), `--k` (10), `--metric cosine|l2`,
`--index flat|hnsw|both`, `--M`, `--ef-construction`, `--ef-search 10,20,50,100,200,400`,
`--heuristic 0|1`, `--runs` (3), `--seed`, `--csv PATH`, `--md PATH`.

- Synthetic: clustered Gaussians (e.g. 100 centres, σ configurable), queries
  drawn from the same distribution but not from the base set.
- fvecs/ivecs loader; SIFT1M lives in `data/sift/` (gitignored); use the first
  `n` base vectors and the first `nq` queries, ground truth recomputed with
  Flat (the shipped ivecs ground truth is for the full 1M).
- Per run: build time, insert/s, recall@k, QPS (median of `--runs`, one
  warm-up pass discarded), p50/p95/p99 latency, RSS before/after build
  (`getrusage` / mach task info on macOS), engine `memoryBytes()`.
- Output header: CPU model (`sysctl machdep.cpu.brand_string` on macOS,
  `/proc/cpuinfo` on Linux), compiler id/version (`__VERSION__`), build type
  and flags (pass `CMAKE_CXX_FLAGS_RELEASE` in via a compile definition),
  dataset, n, dim, k, seed, "single-threaded".
- `bench/run_all.sh` reproduces every table in `docs/benchmarks.md`;
  `bench/plot.py` draws recall@10 vs QPS (log y) with Flat as a point.
- `scripts/get_sift.sh` downloads and extracts SIFT1M into `data/sift/`.

## WebAssembly (T10)

Replace embind with a plain C API in `src/wasm/lattice_wasm.cpp`
(`extern "C"`, `EMSCRIPTEN_KEEPALIVE`), delete `src/wasm/bindings.cpp`:

```c
int    lattice_create(int dim, int metric /*0 cos,1 l2,2 dot*/, int index /*0 flat,1 hnsw*/,
                      int M, int ef_construction, int seed);          // handle, <0 on error
void   lattice_destroy(int h);
int    lattice_add(int h, const char* id, const float* vec, const char* meta_kv, int meta_len); // 0 ok
int    lattice_add_batch(int h, int n, const char* ids /* \0-separated */, const float* vecs);
int    lattice_search(int h, const float* q, int k, int ef_search,
                      int* out_slots, float* out_scores);             // returns count
int    lattice_id(int h, int slot, char* out, int cap);               // id for a slot
int    lattice_size(int h);
int    lattice_serialize(int h, uint8_t** out_ptr);                   // returns length; free with lattice_free
int    lattice_deserialize(int h, const uint8_t* data, int len);
void   lattice_free(void* p);
const char* lattice_last_error(void);
```

(Shape is a guide; keep it small. Metadata passing is optional for the demo
because the JS side keeps chunk text by id.) Link flags: `-O3`,
`-sMODULARIZE=1 -sEXPORT_ES6=1 -sALLOW_MEMORY_GROWTH=1
-sENVIRONMENT=web,worker,node -sEXPORTED_FUNCTIONS=[...] -sEXPORTED_RUNTIME_METHODS=[HEAPF32,HEAPU8,HEAP32,...]`,
`-fno-exceptions` is not possible (the core throws), so keep exceptions and
catch them at the C boundary. Option `LATTICE_WASM_SIMD` adds `-msimd128`.
Output `web/dist/lattice.{js,wasm}` (gitignored; built in CI and by
`scripts/build_wasm.sh`).

`web/lattice.js` – plain ES module wrapper, no build step:

```js
const lattice = await Lattice.load(url?);             // instantiates the module once
const index = lattice.createIndex({ dim, metric: 'cosine', index: 'hnsw', M: 16, efConstruction: 200, seed: 42 });
index.add(id, float32Array);  index.addBatch(ids, float32ArrayFlat);
index.search(float32Array, k, { efSearch }) // -> [{ id, score }]
index.size(); index.serialize() /* Uint8Array */; index.deserialize(bytes); index.dispose();
```

`web/test_wasm.mjs` (node) builds a small fixed dataset, runs native via the
`lattice_bench`/a tiny `wasm_parity` native tool writing JSON, and asserts the
same top-k ids for Flat and HNSW. Report `.wasm` raw and gzipped size into
`docs/benchmarks.md`. The old TS wrapper, OPFS/IndexedDB helpers and old demo
are replaced; IndexedDB persistence (stretch) can come back as
`web/storage.js` using `serialize()`.

## Demo (T11)

Static, no bundler, served from `web/` (GitHub Pages root = `web/`):
`index.html`, `app.js` (UI), `worker.js` (Transformers.js + Lattice, both in
the worker), `chunker.js`, `corpus/` (small public-domain or repo-docs text).
Transformers.js from jsDelivr pinned to an exact version,
`Xenova/all-MiniLM-L6-v2`, `pooling: 'mean', normalize: true`. Builds both a
Flat and an HNSW index over the same chunks; toggle shows top-5 with scores,
search ms, embed ms, and recall@5 of HNSW vs Flat for that query. Clear note:
"the model downloads once from a CDN; after that no document text leaves your
device". Also `bench/embed_corpus.mjs` (node, same model) writes
`data/text/*.fvecs` for the benchmark's text-embedding dataset.

## CI (T3) and Pages

`.github/workflows/ci.yml`: matrix ubuntu-latest × {gcc, clang} × {Debug,
Release} with `-DLATTICE_WERROR=ON`, `ctest --output-on-failure`; a
`sanitizers` job (clang, Debug, `-DLATTICE_SANITIZE=ON`); a `wasm` job
(`mymindstorm/setup-emsdk`, pinned emsdk version) that builds, runs
`node web/test_wasm.mjs`, prints raw/gzip size to the job summary and uploads
the artifacts. `.github/workflows/pages.yml`: build WASM, copy `web/` (with
`dist/`) and deploy with `actions/deploy-pages`.

## Work split

| Phase | Tasks | Agent | Notes |
|---|---|---|---|
| A | T1, T2, T3 | Sonnet | hygiene, Catch2, CMake options, CI |
| B | T4, T5 | Sonnet | engine owns vectors; bounded heap |
| C1 | T7, T9 | Sonnet | HNSW + persistence (worktree) |
| C2 | T6 | Sonnet | bench harness (worktree, parallel to C1) |
| W | T11 UI | Sonnet | demo against the `web/lattice.js` contract (worktree, starts early) |
| D | T10 | Sonnet | C API, JS wrapper, node parity test |
| E | T8 | Opus runs benchmarks; Haiku for plot/docs plumbing | |
| F | T12, T13 | Haiku drafts, Opus checks every number | |
