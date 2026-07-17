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
    std::vector<Document> documents;
};
```

Responsibilities:

- Insert documents
- Remove documents
- Update documents
- Search documents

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

Search behavior should be defined behind an interface.

```cpp
class SearchEngine
{
public:
    virtual SearchResult search(...) = 0;
};
```

Why this matters:

- `FlatSearch` can power v1.
- `HNSWSearch` can be introduced later without changing the collection API.
- More advanced strategies such as IVF or PQ can fit the same contract.

This is a straightforward strategy pattern: the collection uses a search
strategy, not a hardcoded algorithm.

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

- HNSW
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
