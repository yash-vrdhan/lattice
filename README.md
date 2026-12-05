[![CI](https://github.com/yash-vrdhan/lattice/actions/workflows/ci.yml/badge.svg)](https://github.com/yash-vrdhan/lattice/actions/workflows/ci.yml)

# Lattice

A browser-first vector search engine built in modern C++.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Notes

- Cosine collections normalize vectors at insert (and queries at search) and
  score with a dot product, so `find()` returns the normalized embedding.
  Zero vectors are rejected with `std::invalid_argument`.
- `Collection::find()` returns `std::optional<Document>` (a copy);
  `documents()` returns copies by value.
- `flat_micro` (`bench/flat_micro.cpp`) compares the old and new flat search.

## Architecture

Lattice is a vector search engine that manages collections of documents and
provides efficient similarity search.

The v1 architecture separates three concerns:

- Collections organize documents and expose the user-facing data model.
- The storage engine owns persistence.
- The search engine owns retrieval.

This keeps storage, indexing, and distance computation replaceable rather than
hardwiring early implementation choices into the public API.

See [docs/architecture.md](docs/architecture.md) for the full design.

## First Milestone

The first coding milestone is an in-memory vector search engine built from:

- `Document`
- `Metadata`
- `Collection`
- `CosineDistance`
- `FlatSearch`

That gives the project a usable core before adding persistence, approximate
search, browser storage, or low-level performance work.

## Planned Features

After the core is stable, the roadmap includes:

- Flat Index
- HNSW
- WebAssembly
- IndexedDB persistence
- SIMD acceleration
- Metadata filtering
- Hybrid search
