# Lattice v1 Architecture

## First Principle

Lattice is a vector search engine that manages collections of documents and
provides efficient similarity search.

HNSW, IndexedDB, WebAssembly, SIMD, and similar concerns are implementation
details. They matter, but they should not define the shape of the core system.

## System Overview

The architecture is intentionally split into three primary subsystems:

- Collections
- Storage engine
- Search engine

```text
                    Lattice
                       |
      +----------------+----------------+
      |                |                |
 Collections      Storage Engine   Search Engine
      |                |                |
 Documents        Binary/IndexedDB   Flat/HNSW
      |
 Embeddings
      |
 Metadata
```

This separation keeps responsibilities clear:

- Collections organize and expose data.
- Storage persists and restores data.
- Search performs retrieval over vectors.

Changing one subsystem should not require rewriting the others.

## Core Types

### `Lattice`

`Lattice` is the root object and public entry point.

```cpp
class Lattice
{
public:
    void createCollection(...);
    void deleteCollection(...);
    Collection& collection(...);
};
```

Responsibilities:

- Manage collections
- Load and save database state
- Expose the public API

Non-responsibilities:

- It should not implement search algorithms directly.
- It should not own distance logic.
- It should not embed persistence details into the public surface.

### `Collection`

`Collection` is the unit of organization, similar to a table in SQL.

```cpp
class Collection
{
private:
    std::unique_ptr<SearchEngine> engine;          // owns the vectors
    std::vector<std::string> ids;                  // by slot
    std::vector<Metadata> metadata;                // by slot
    std::unordered_map<std::string, std::size_t> slot_of;
};
```

Responsibilities:

- Insert documents
- Remove documents
- Update documents
- Search documents

`find()` returns a materialized `std::optional<Document>` and `documents()`
returns copies, because the vectors live in the engine.

`Collection` should own the logical data model, but delegate retrieval to a
search engine abstraction.

### `Document`

`Document` is the smallest searchable object.

```cpp
struct Document
{
    std::string id;
    std::vector<float> embedding;
    Metadata metadata;
};
```

Responsibilities:

- Carry a unique identifier
- Store the vector embedding
- Store metadata associated with the vector

### `Metadata`

For v1, metadata should stay simple.

```cpp
using Metadata = std::unordered_map<std::string, std::string>;
```

This is intentionally narrower than JSON. It avoids pulling flexible but noisy
representation concerns into the first version.

Possible future extensions:

- Numeric values
- Boolean values
- Richer filter expressions
- Serialized JSON interchange

## Search Abstractions

### `SearchEngine`

Search behavior is defined behind an interface
(`include/lattice/search/search_engine.hpp`). The engine **owns the vectors**:
exactly one contiguous, row-major copy per vector, addressed by dense slot. The
`Collection` owns ids, metadata and an `id -> slot` map and never stores a
second copy of the embedding.

```cpp
struct Hit { std::size_t slot; float score; };
using SlotFilter = std::function<bool(std::size_t slot)>;

class SearchEngine {
public:
    virtual void add(std::size_t slot, const float* vec, std::size_t dim) = 0;  // slot == size()
    virtual std::vector<Hit> search(const float* q, std::size_t dim, std::size_t k,
                                    const SlotFilter* filter = nullptr) const = 0;
    virtual std::size_t size() const noexcept = 0;
    virtual const float* vector(std::size_t slot) const = 0;
    virtual void update(std::size_t slot, const float* vec, std::size_t dim);  // default throws
    virtual void removeSwap(std::size_t slot);   // last slot moves into `slot`; default throws
    virtual void clear() = 0;
    virtual void reserve(std::size_t n, std::size_t dim);
    virtual std::size_t dimension() const noexcept = 0;
};
```

- `search` returns `Hit`s sorted best-first. Cosine and dot product scores are
  similarities (higher is better); Euclidean is the true L2 distance (lower is
  better).
- The Collection turns the metadata filter into a `SlotFilter` and converts
  hits into `SearchResult` (id + metadata copy) only for the k winners.
- The Collection builds its engine in one factory function from `IndexConfig`;
  `IndexType::Hnsw` builds an `HnswSearch`.
- Cosine: the Collection normalizes vectors at insert and queries at search
  (zero vectors throw `std::invalid_argument`), so the engine scores with a
  plain dot product and `find()` returns the normalized embedding. Euclidean
  ranks by squared L2 and applies `sqrt` only to the k winners.
- `FlatSearch` (exact brute force, bounded heap of size k) and `HnswSearch` (below) are the implementations. Distance
  kernels (`dot`, `l2sq`, `norm`, `normalize`) live in
  `include/lattice/distance/kernels.hpp` and are written for auto-vectorization.

Why this matters:

- `HnswSearch` slots in without changing the collection API.
- More advanced strategies such as IVF or PQ can fit the same contract.

This is a straightforward strategy pattern: the collection uses a search
strategy, not a hardcoded algorithm.

### `HnswSearch`

Approximate search (Malkov & Yashunin) in `search/hnsw_search.{hpp,cpp}`.

- Parameters (`HnswParams`): `M` (max links on levels >= 1; level 0 allows
  `2*M`), `ef_construction`, `ef_search`, `seed`, `heuristic` (Algorithm 4
  neighbour selection with pruned-connection refill vs the M closest).
- Levels are drawn from `std::mt19937_64(seed)` with `mL = 1/ln(M)`, so the
  same insertion order always builds the same graph.
- Cosine and Euclidean only (dot product throws `std::invalid_argument`).
  Internally everything is a distance (`1 - dot` or squared L2); public scores
  match `FlatSearch`.
- Insert-only: `update`/`removeSwap` on the engine, and `Collection::remove` or
  an embedding-changing `Collection::update`, throw `std::logic_error`.
  A metadata-only update is allowed (the normalized input must match the stored
  vector within 1e-6).
- Single-threaded; `search` uses a mutable visited-set scratch and is not
  thread-safe. Filters are applied when adding to the result set; the walk
  still passes through non-matching nodes.
- Persistence stores no graph: vectors and metadata go through
  `BinaryStorage`, and `load`/`deserialize`/`importDatabase` rebuild the graph
  by re-inserting in slot order (deterministic given the seed). Rebuild costs
  about as much as the original build. The `LATD` database format (version 2)
  stores each collection's metric and `IndexConfig`; version 1 files load as Flat.

### `DistanceMetric`

Distance computation should also be abstract.

```cpp
class DistanceMetric
{
public:
    virtual float compute(...) = 0;
};
```

Expected implementations:

- `CosineDistance`
- `L2Distance`
- `DotProductDistance`

This avoids coupling search algorithms to a single similarity definition.

## Storage Abstractions

### `StorageEngine`

Persistence belongs behind an interface for the same reason as search.

```cpp
class StorageEngine
{
public:
    virtual void save(...) = 0;
    virtual void load(...) = 0;
};
```

Expected implementations:

- `MemoryStorage`
- `BinaryStorage`
- `IndexedDbStorage`
- `OpfsStorage`

The rest of the system should not care whether documents came from RAM, a
binary file, IndexedDB, or another backend.

## Class Relationships

```text
                    Lattice
                       |
           +-----------+------------+
           |                        |
      Collection               StorageEngine
           |
        Document
           |
        Metadata
           |
      SearchEngine
           |
     DistanceMetric
```

The dependency direction should remain clean:

- `Lattice` orchestrates collections and storage.
- `Collection` works with documents and delegates retrieval.
- `SearchEngine` depends on a `DistanceMetric`.
- Storage stays orthogonal to search.

## Folder Layout

The initial layout should keep public headers distinct from implementation
files.

```text
include/
    lattice/
        lattice.hpp
        collection.hpp
        document.hpp
        metadata.hpp
        search/
        storage/
        distance/
src/
    lattice/
    collection/
    search/
    storage/
    distance/
tests/
benchmarks/
examples/
docs/
```

Why this structure:

- `include/lattice/` gives users stable public include paths.
- `src/` can evolve internally without breaking consumers.
- `tests/`, `benchmarks/`, and `examples/` stay first-class from the start.

Example public include:

```cpp
#include <lattice/lattice.hpp>
```

## Design Rules

The project should follow these constraints early:

- Single responsibility per class
- Program to interfaces for search, storage, and distance
- Start with brute-force flat search before approximate indexing
- Keep algorithms separate from persistence
- Treat browser integration as a delivery target, not the core architecture

## What Not To Build Yet

These should not be part of the first implementation milestone:

- WebAssembly
- IndexedDB
- Multithreading
- SIMD

Those are meaningful additions, but they depend on a stable core. Building them
before the core abstractions exist increases rewrite risk.

## v1 Coding Milestone

The first milestone should implement only:

- `Document`
- `Metadata`
- `Collection`
- `CosineDistance`
- `FlatSearch`

That is enough to produce a functioning in-memory vector search engine with a
clean path to future storage engines, search strategies, and browser-specific
delivery.
