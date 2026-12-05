# Lattice web demo

Static site, no build step, no framework. GitHub Pages serves this directory as the site root.

```sh
python3 -m http.server 8765 --directory web
# open http://localhost:8765
```

It must be served over HTTP (ES modules and module workers do not load from `file://`).

- `index.html`, `style.css`, `app.js`: UI (main thread only).
- `worker.js`: Transformers.js embedder (`Xenova/all-MiniLM-L6-v2`, pinned jsDelivr import) plus the Flat and HNSW Lattice indexes.
- `chunker.js`: ~500-character paragraph/heading chunker, shared with `bench/embed_corpus.mjs`.
- `lattice.js`: ES-module wrapper around the WebAssembly build (`Lattice.load()`, `createIndex()`, ...). It loads `./dist/lattice.js` and `./dist/lattice.wasm`; build them with `scripts/build_wasm.sh` (`web/dist/` is gitignored; `--simd` also writes `lattice_simd.*`).
- `test_wasm.mjs`: parity test against the native build (`NATIVE_PARITY=build/rel/wasm_parity node web/test_wasm.mjs`). `bench_wasm.mjs`: Node micro-benchmark.
- `corpus/`: built-in sample (public-domain Aesop fables, plus `architecture.md`). Add new files to `corpus/manifest.json`.

Privacy: the model (~23 MB) downloads once from a CDN and is cached by the browser. Chunking, embedding and search run locally; user files are read with `FileReader` and never uploaded.
