[![CI](https://github.com/yash-vrdhan/lattice/actions/workflows/ci.yml/badge.svg)](https://github.com/yash-vrdhan/lattice/actions/workflows/ci.yml)

# Lattice

Lattice: a small C++17 vector search engine (exact + HNSW) that compiles to WebAssembly, so semantic search over private documents runs in the browser with no server and no API key.

**Demo:** <https://yash-vrdhan.github.io/lattice/> (served by GitHub Pages once it is enabled for the repo)

<!-- demo GIF: docs/img/demo.gif -->

## Why

Vector search is the retrieval layer under RAG. Lattice is that layer built from
scratch and measured: an exact (Flat) index as ground truth, an HNSW index for
speed, and a browser demo that embeds your documents locally and lets you compare
the two side by side.

The design has three subsystems, kept separate so each can be replaced:

```
            +--------------------------+
            |        Collection        |  documents, metadata, filters
            +------+-------------+-----+
                   |             |
        +----------v---+     +---v-----------------+
        |   Storage    |     |   SearchEngine      |
        | Binary/Memory|     |  FlatSearch (exact) |
        +--------------+     |  HnswSearch (ANN)   |
                             +---------------------+
```

See [docs/architecture.md](docs/architecture.md) for the full design.

## Results

SIFT1M, first 100,000 vectors, L2, k=10, 1,000 queries, single-threaded, on an
Apple M2 (8 cores, 8 GB), Apple LLVM 21.0.0 (clang-2100.4.1.1), Release
`-O3 -DNDEBUG`. HNSW is M=16, ef_construction=200. Speedup is HNSW QPS divided by
Flat QPS from the rows below.

![Recall@10 vs QPS, SIFT 100k, L2](docs/img/recall_qps_SIFT1M_n100000_d128_l2.png)

| index | ef_search | recall@10 | QPS | p50 ms | speedup vs Flat |
|---|---|---|---|---|---|
| flat | - | 1.0000 | 545.6 | 1.829 | 1.0x |
| hnsw | 20 | 0.9232 | 27842.7 | 0.036 | 51.0x |
| hnsw | 50 | 0.9844 | 14038.8 | 0.073 | 25.7x |
| hnsw | 100 | 0.9972 | 8117.3 | 0.127 | 14.9x |
| hnsw | 200 | 0.9997 | 4642.7 | 0.220 | 8.5x |

WebAssembly: `lattice.wasm` is 93462 bytes gzipped (250602 raw). On the same
SIFT 100k workload the non-SIMD WASM build runs 2.29x slower than native for Flat
and 1.85x slower for HNSW at ef_search 50 (Node). Everything else (synthetic data,
M and neighbour-selection ablations, scaling, WASM SIMD, and the browser demo's
embedding-versus-search timings) is in [docs/benchmarks.md](docs/benchmarks.md).

## Quick start

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

(The test suite fetches Catch2 with CMake FetchContent on first configure.)

### C++

```cpp
#include <iostream>
#include <memory>
#include <lattice/collection.hpp>
#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/storage/binary_storage.hpp>

int main() {
    lattice::IndexConfig config;
    config.type = lattice::IndexType::Hnsw;
    config.hnsw.M = 16;
    config.hnsw.ef_construction = 200;
    config.hnsw.ef_search = 50;

    lattice::Collection collection(std::make_shared<lattice::CosineSimilarity>(), config);

    collection.insert({"doc-1", {1.0f, 0.0f, 0.0f}, {{"topic", "cats"}}});
    collection.insert({"doc-2", {0.9f, 0.1f, 0.0f}, {{"topic", "cats"}}});
    collection.insert({"doc-3", {0.0f, 1.0f, 0.0f}, {{"topic", "dogs"}}});

    // Top 2 results whose metadata has topic == "cats".
    for (const auto& hit : collection.search({1.0f, 0.05f, 0.0f}, 2, {{"topic", "cats"}})) {
        std::cout << hit.id << " " << hit.score << "\n";
    }

    lattice::BinaryStorage storage;
    collection.save(storage, "docs.latc");
}
```

Link against the `lattice` CMake target (for example `add_subdirectory(lattice)` and
`target_link_libraries(app PRIVATE lattice)`).

### JavaScript (WebAssembly)

Build the module with `scripts/build_wasm.sh` (needs Emscripten; writes `web/dist/`),
then use the plain ES module [web/lattice.js](web/lattice.js):

```js
import { Lattice } from './lattice.js';

const lattice = await Lattice.load();
const index = lattice.createIndex({
  dim: 384, metric: 'cosine', index: 'hnsw', M: 16, efConstruction: 200, seed: 42,
});

index.add('doc-1', new Float32Array(384).fill(0.05));           // one vector
index.addBatch(['a', 'b'], new Float32Array(2 * 384).fill(0.1)); // many, row-major

const hits = index.search(new Float32Array(384).fill(0.05), 5, { efSearch: 50 });
// -> [{ id: 'doc-1', score: ... }, ...]

const bytes = index.serialize();   // Uint8Array, e.g. to store in IndexedDB
index.deserialize(bytes);          // HNSW graph is rebuilt on load
index.dispose();
```

The demo in [web/](web/) embeds text with Transformers.js and all-MiniLM-L6-v2
inside a Web Worker and feeds the vectors to Lattice.

## How it works

- **Cosine**: vectors are normalized at insert (and queries at search), so cosine
  is a dot product. `find()` therefore returns the normalized embedding. Zero
  vectors are rejected.
- **Flat**: scores every vector and keeps the best k in a bounded heap; exact, and
  the ground truth for recall.
- **HNSW**: insert-only, seeded and deterministic, with these parameters:
  - `M` (default 16): neighbours per node on upper levels; level 0 keeps `2*M`.
  - `ef_construction` (default 200): candidate list size while inserting.
  - `ef_search` (default 50): candidate list size per query; the effective value
    is `max(ef_search, k)`. Raise it for recall, lower it for speed.
- **Persistence**: `BinaryStorage` saves vectors and metadata (`LATC` file format),
  also as an in-memory byte buffer for WASM. The HNSW graph is not stored; it is
  rebuilt when a collection is loaded.
- **Metadata filter**: a search can pass a `Metadata` map; a document matches if
  every key/value pair is present with exactly that value.

## Limitations

- HNSW is insert-only: no delete and no embedding update.
- Single-threaded; search is not thread-safe.
- HNSW supports cosine and L2, not dot product (Flat supports all three).
- The metadata filter is exact-match AND only.
- No quantization.
- The default WASM build does not use SIMD (`scripts/build_wasm.sh --simd` builds a
  `-msimd128` variant).

## Roadmap

- SIMD by default in the WASM build
- Deletes (tombstones)
- IndexedDB persistence polish
- Filtered-search benchmarks
- Hybrid search

## Licence

MIT. See [LICENSE](LICENSE).
