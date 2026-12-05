# Lattice – Weekend Build Spec and LinkedIn Launch Plan

Dec 5, 2026

> Saved from the planning doc. `docs/PLAN.md` holds the implementation plan and
> how it adapts this spec to the local work committed in `e77d3b8` (multiple
> metrics, metadata filtering, the `Lattice` database class, WASM bindings),
> which this spec was written without.

## 1. Where Lattice stands today

A clean, small C++17 core with exact search and binary persistence, but no
benchmarks, no approximate index, no WebAssembly and no demo.

| Area | State | Notes |
|---|---|---|
| Document | Done | id, `std::vector<float>` embedding, `Metadata` (`unordered_map<string,string>`) |
| Collection | Done | insert, update, remove, find, search, save, load, size, dimension; rejects dimension mismatches |
| Distance | Partial | CosineSimilarity works; `euclidian_distance.hpp` is misspelled |
| FlatSearch | Done, slow path | Builds a `SearchResult` (copying metadata) for every document, then `partial_sort` |
| Storage | Done | `StorageEngine`, `MemoryStorage`, `BinaryStorage` (magic `LATC`, version 1) |
| Tests | Thin | plain `assert`, which Release builds disable via `NDEBUG` |
| Docs | Good design, no usage | README has no build steps, example, numbers or CI |
| HNSW, WASM, IndexedDB, SIMD, filtering, hybrid | Not started | |

Mismatches to fix first:

- `architecture.md` describes a `SearchEngine` interface, but `Collection` holds a concrete `FlatSearch`. HNSW needs that interface.
- `Readme.md` should be `README.md`; `euclidian` is misspelled.

## 2. The idea and product pitch

Pitch Lattice as "the retrieval layer under RAG, built from scratch and
measured honestly", ending in a demo where private documents are searched
entirely in the browser. Not the first or fastest browser vector database: the
edge is rigour and clarity, not novelty.

**One-line pitch:** Lattice: a small C++17 vector search engine (exact + HNSW)
that compiles to WebAssembly, so semantic search over private documents runs in
the browser with no server and no API key.

### The demo

1. Load a sample corpus (or drop in your own .md / .txt files); text is chunked in the browser.
2. Chunks are embedded in the browser with Transformers.js and all-MiniLM-L6-v2 (384 dimensions, ~23 MB), in a Web Worker.
3. Vectors go into Lattice (WASM). Queries return the top 5 chunks with scores and query time in ms.
4. A toggle switches Flat (exact) versus HNSW and shows recall and speed side by side.
5. Exact copy: the model downloads once from a CDN, after which no document text leaves the device.

Landscape (unverified, context only): EdgeVec, ruvector-wasm, idbvec (Rust),
WebANNS (research).

Claims to avoid: "first", "fastest", "production-ready", "beats FAISS".
Claims allowed if the numbers hold: "from scratch in C++17", "HNSW reaching X%
recall@10 at Y× the speed of exact search on [dataset]", "runs fully in the
browser", "Z KB of WASM gzipped".

## 3. Weekend scope

| Priority | Item |
|---|---|
| Must | Repo hygiene: README.md, build/usage steps, licence, CI badge, rename euclidian → euclidean |
| Must | Real test framework that survives Release builds; run in CI |
| Must | Fix FlatSearch: score first, bounded heap top-k, copy metadata only for winners |
| Must | `SearchEngine` interface used by Collection |
| Must | Benchmark harness: recall@10, QPS, p50/p95, build time, memory; synthetic + one real dataset |
| Should | HNSW (insert-only, single-threaded, cosine), M / ef_construction / ef_search configurable |
| Should | HNSW persistence: save vectors, rebuild graph on load, report build time |
| Should | Emscripten build, small C API, JS wrapper, static demo, GitHub Pages deploy |
| Stretch | WASM SIMD (`-msimd128`) measured; IndexedDB persistence; metadata filtering |
| Cut | Hybrid search, quantization, multi-threading, deletes in HNSW, landing site |

Ship gates:

- [ ] Tonight: all "Must" hygiene and flat-search items merged with CI green.
- [ ] Sunday 1 pm: benchmark harness producing a results table.
- [ ] Sunday 5 pm: HNSW tests passing with recall > 0.90 at some ef_search.
- [ ] Sunday 9 pm: WASM demo working locally.

## 4. Technical plan

Keep the three-way split (collections, storage, search); make search a real
interface so Flat and HNSW are interchangeable and the WASM build only wraps the
public API.

Target layout: `README.md`, `LICENSE`, `.github/workflows/{ci,pages}.yml`,
`include/lattice/search/{search_engine,flat_search,hnsw_search}.hpp`,
`src/search/hnsw_search.cpp`, `src/wasm/lattice_wasm.cpp`, `bench/`,
`tests/` (framework-based, + hnsw_test, flat_vs_hnsw_test),
`web/` (index.html, worker.js, lattice.js), `docs/benchmarks.md`.

Design decisions:

1. **SearchEngine interface.** Indexes return lightweight hits; Collection converts them to `SearchResult` at the end.
   ```cpp
   struct Hit { std::size_t slot; float score; };
   class SearchEngine {
   public:
       virtual ~SearchEngine() = default;
       virtual void add(std::size_t slot, const float* vec, std::size_t dim) = 0;
       virtual std::vector<Hit> search(const float* q, std::size_t dim, std::size_t k) const = 0;
       virtual std::size_t size() const noexcept = 0;
   };
   ```
2. **Contiguous vector storage.** One row-major `std::vector<float>` indexed by slot. Normalize at insert so cosine becomes a dot product; document it.
3. **Flat search.** Score every slot, bounded min-heap of k, sort only the winners. Exact baseline and recall ground truth.
4. **HNSW.** Insert-only, single-threaded, deterministic seed. M=16, M0=2M, ef_construction=200, ef_search per query, level multiplier 1/ln(M). Simple neighbour selection first, then the paper's heuristic; measure the difference. Visited array with epoch counter. Deletes throw a clear error.
5. **Persistence.** Save vectors + metadata through BinaryStorage; rebuild the graph on load and report rebuild time. Buffer-based serialize/deserialize for WASM.
6. **Benchmark harness.** Flags: dataset, n, dim, k, M, ef_construction, ef_search list, seed. Datasets: synthetic clustered Gaussians; SIFT1M first 100k (.fvecs); a text-embedding set from the demo's embedding script. Flat ground truth. Record CPU, compiler, flags. CSV + Markdown table in `docs/benchmarks.md`.
7. **WASM.** Emscripten, plain C API (create, add, search, size, serialize), typed-array arguments (smaller than embind). `-O3`, `MODULARIZE`, `EXPORT_ES6`, `ALLOW_MEMORY_GROWTH`, `ENVIRONMENT=web,worker`. Report .wasm size raw and gzipped. Later try `-msimd128`.
8. **CI.** `-Wall -Wextra -Wpedantic`, Debug and Release, ASan+UBSan job, WASM job uploading the .wasm and its size, Pages deploys `web/`.

Ground rules:

- Never invent or estimate benchmark numbers; run and paste real output with machine details.
- Small commits in `feat:` / `fix:` / `docs:` style.
- No heavy dependencies (Catch2/GoogleTest via FetchContent is fine).
- Don't change public names without updating `docs/architecture.md` and the README.
- Never commit large datasets; download via script and `.gitignore` them.

## 5. Metrics

The one chart: recall@10 vs QPS, Flat as a point, HNSW as a curve over ef_search.

| Metric | How | Report as | Hypothesis |
|---|---|---|---|
| Recall@10 | HNSW vs Flat, 1,000 held-out queries | Curve over ef_search (10, 20, 50, 100, 200, 400) | ≥ 0.95 at some ef_search |
| QPS | Single thread, warm-up discarded, median of 3–5 runs | Same curve; Flat as a point | Several × Flat at n=100k |
| Latency p50/p95 | Per-query timing | ms, native and browser | Sub-ms HNSW at moderate ef |
| Speedup | HNSW QPS / Flat QPS at a stated recall | One number with n, dim, recall | ≥ 10× at n=100k |
| Scaling | n = 10k, 50k, 100k (250k if time) | Flat vs HNSW latency table | |
| Build cost | Insert time | s and inserts/s | Report only |
| Memory | RSS before/after build | MB, bytes per vector | Report only |
| Disk size | BinaryStorage file size | MB per 100k × 384d | Report only |
| Ablation | M ∈ {8,16,32}; simple vs heuristic selection | Recall/QPS table | Heuristic improves recall |
| WASM size | raw and gzipped | KB | Report only |
| WASM vs native | Same data and queries | Slowdown ratio | Report only |
| Demo reality check | MiniLM embed time per chunk/query vs search time | ms | Embedding likely dominates |

Credibility: state machine, compiler, flags, dataset, n, dim, k, seed,
single-threaded; commit scripts and raw tables; compare like with like; publish
disappointing numbers with a one-line explanation.

## 6. Tasks

Each task has an acceptance test (AC); do not move on until it passes.

- [ ] **T1 Hygiene.** README.md rename; euclidean rename; MIT LICENSE; ignore build/. AC: clean Release and Debug builds.
- [ ] **T2 Real tests.** Catch2 via FetchContent; port tests. AC: pass in Release; a deliberately broken expectation fails ctest in Release (then revert).
- [ ] **T3 CI.** Ubuntu, gcc+clang, Debug+Release, `-Wall -Wextra -Wpedantic`, ctest; ASan/UBSan job. AC: green run and README badge.
- [ ] **T4 Search interface.** `SearchEngine` + `Hit`; Collection owns a SearchEngine. AC: public API unchanged; tests pass; architecture.md updated.
- [ ] **T5 Faster flat search.** Contiguous storage, normalized at insert, bounded-heap top-k, metadata only for winners. AC: matches old results (ties aside); micro-benchmark shows improvement.
- [ ] **T6 Benchmark harness.** `bench/lattice_bench`, synthetic + .fvecs loader; recall@10, QPS, p50/p95; CSV + `docs/benchmarks.md` with CPU/compiler/flags. AC: one command reproduces a Flat table at n=100k, dim=128.
- [ ] **T7 HNSW.** Per section 4. AC: recall@10 ≥ 0.90 at some ef_search on 10k synthetic; edge cases tested (empty, k > n, wrong dim); sanitizers clean.
- [ ] **T8 HNSW benchmark.** ef_search sweep; M ablation (8/16/32); neighbour selection ablation; n = 10k/50k/100k; `bench/plot.py`. AC: chart and tables committed; `docs/post-numbers.md` lists figures to quote.
- [ ] **T9 Persistence.** Save/load HNSW collection (rebuild on load); buffer serialize/deserialize. AC: round-trip gives identical top-k; rebuild time reported.
- [ ] **T10 WebAssembly.** Emscripten preset, plain C API, JS wrapper, size raw+gzip. AC: `node web/test_wasm.mjs` matches native top-k on a fixed dataset.
- [ ] **T11 Demo page.** Transformers.js MiniLM in a Worker, sample corpus, Flat/HNSW toggle, latency, "no document text leaves your device". AC: works in Chrome; no requests carry document text after model load; deployed on Pages.
- [ ] **T12 README.** Pitch, architecture sketch, 3-command quick start, chart + table, limitations, roadmap, GIF placeholder. AC: a stranger can build and test in three commands.
- [ ] **T13 Post kit.** `docs/post-numbers.md` with exact figures, machine details, links; list unsupported claims. AC: every number appears in a committed benchmark output.

## 7–9. Schedule, LinkedIn launch, profile alignment

Kept in the original planning doc (not needed by the build). Key rule that
applies to the repo: every number in the post must trace to a committed file;
do not claim beating existing libraries, production readiness, or any number
the benchmark did not print.
