# Post numbers (T13)

Figures for the launch posts, each traced to a committed file. Base commit: 974a579.
Sources used: `docs/benchmarks.md`, `bench/results/results.csv`, and `git log`.
Citation forms: `(source: docs/benchmarks.md, section "<heading>")`,
`(source: bench/results/results.csv, label "<label>", ef_search <x>)`, and
`(source: git log, commit <hash>)` for commit messages.

Derived numbers are shown with their formula, and rounding is shown in brackets.

---

## 1. Machine and method

All values from the header of `docs/benchmarks.md`, section "Flat, SIFT 100k, L2"
(the SIFT tables use the same header).

| Item | Value |
|---|---|
| CPU | Apple M2 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| Cores / RAM | 8 cores / 8 GB (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| OS | Darwin 27.0.0 arm64 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| Compiler | Apple LLVM 21.0.0 (clang-2100.4.1.1) (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| Build flags | Release -O3 -DNDEBUG (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| Threads | single-threaded (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| Dataset | fvecs (sift_base.fvecs): first n vectors of SIFT1M base, first nq of the query file (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2"; method in section "Method") |
| n | 100000 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| dim | 128 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| nq | 1000 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| k | 10 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| metric | l2 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| seed | 42 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| HNSW | M=16, ef_construction=200 (source: bench/results/results.csv, label "ef_search sweep, SIFT 100k, L2", ef_search 50, columns M and ef_construction) |
| QPS method | median of the timed passes after one discarded warm-up pass (source: docs/benchmarks.md, section "Method") |
| Date | 2026-12-05 (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |

Warm-up and timing: QPS is the median of the timed passes after one discarded warm-up
pass. Per-query p50/p95/p99 come from that median pass (source: docs/benchmarks.md,
section "Method").

---

## 2. Headline figures for Post 1

Primary dataset: SIFT 100k, L2. Recommended operating point: ef_search 50. High-recall
alternative: ef_search 100.

| Bracket | Value | Source |
|---|---|---|
| [n] | 100,000 (100000) | (source: docs/benchmarks.md, section "ef_search sweep, SIFT 100k, L2") |
| [dim] | 128 | (source: docs/benchmarks.md, section "ef_search sweep, SIFT 100k, L2") |
| [CPU] | Apple M2, 8 cores, 8 GB, single-threaded | (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2") |
| HNSW [R]% recall@10 | 98.44% (0.9844), ef_search 50 | (source: bench/results/results.csv, label "ef_search sweep, SIFT 100k, L2", ef_search 50) |
| at [Q] QPS | 14038.8 QPS, ef_search 50 | (source: bench/results/results.csv, label "ef_search sweep, SIFT 100k, L2", ef_search 50) |
| exact 100% at [Q0] | 100% (1.0000) at 545.6 QPS | (source: docs/benchmarks.md, section "ef_search sweep, SIFT 100k, L2", row flat) |
| [S]x faster at [R]% | 25.7x (14038.8 / 545.6 = 25.73), at 98.44% recall | (source: bench/results/results.csv, label "ef_search sweep, SIFT 100k, L2", ef_search 50) and the flat row in (source: docs/benchmarks.md, section "ef_search sweep, SIFT 100k, L2") |
| Alternative, ef_search 100 | 99.72% (0.9972) recall@10 at 8117.3 QPS; 14.9x (8117.3 / 545.6 = 14.88) | (source: bench/results/results.csv, label "ef_search sweep, SIFT 100k, L2", ef_search 100) |
| WASM [KB] KB gzipped | 91.27 KB (93462 / 1024 = 91.27) for `lattice.wasm` (non-SIMD, gzip -9). Raw 250602 bytes = 244.73 KB (250602 / 1024). | (source: docs/benchmarks.md, section "Size") |
| SIMD variant (optional) | `lattice_simd.wasm` 94166 bytes gzipped = 91.96 KB (94166 / 1024 = 91.96) | (source: docs/benchmarks.md, section "Size") |
| demo query time [ms] | 0.032 ms HNSW (mean of 617 runs); 0.020 ms Flat (mean of 999 runs). Query A, 44 chunks, ef_search 50, k=5, dim 384. | (source: docs/benchmarks.md, section "Per-query times") |
| embedding [E] ms vs searching [S] ms | E = 18 ms (single call, query A, 44 chunks); S = 0.032 ms (HNSW), 0.020 ms (Flat). Embedding is 562.5x HNSW search (18 / 0.032). | (source: docs/benchmarks.md, section "Per-query times"; the 562.5 ratio is 18 / 0.032 from the same table) |

Notes:
- The flat baseline also appears as 545.3 QPS in a separate run (source: docs/benchmarks.md, section "Flat, SIFT 100k, L2"). Using 545.3, the speedup is 25.7x (14038.8 / 545.3 = 25.74). The 545.6 figure is the one used in `README.md` and in the WASM section.
- The demo timings come from a browser session with a 384-dim corpus of 44 chunks. They are not the SIFT numbers.
- "Embedding" is a single call, while search times are means of repeated runs (source: docs/benchmarks.md, section "Browser demo (Chrome, built-in browser)").

---

## 3. Figures for Post 2

**Plain-assert finding: reproduced 2026-12-05 (Opus review), recorded here.**
On commit e77d3b8 (the last commit with `assert`-based tests), line 59 of
`tests/basic_test.cpp` was changed to the deliberately wrong
`assert(collection.size() == 999);` and both configurations were built and run:

```
== Release
1/5 Test #1: lattice_basic_test ...............   Passed    0.47 sec
100% tests passed, 0 tests failed out of 5
== Debug
1/5 Test #1: lattice_basic_test ...............Subprocess aborted***Exception:   0.35 sec
80% tests passed, 1 tests failed out of 5
```

The same deliberate break on the Catch2 suite (current main, `CHECK(collection.size() == 999)`
in the "collection remove" test), Release build:

```
98% tests passed, 1 tests failed out of 45
	 35 - collection remove (Failed)
```

Both changes were reverted. Honest framing: porting to Catch2 did not make tests start
failing (all passed after the port); what changed is that a wrong expectation now fails
in Release too. Before the port, the Release build compiled every check out (NDEBUG).

**Flat search speedup (T5): 6.6x.**
(source: git log, commit 20f2897, "feat: faster flat search (bounded heap, normalized
cosine, flat_micro benchmark)")
- Old flat search: 11.792 ms/query (median)
- New `Collection::search`, flat engine: 1.788 ms/query (median)
- Speedup: 6.6x (11.792 / 1.788 = 6.595, rounded 6.6x)
- Setup in the message: Apple M2, Release, single-threaded, n=100000, dim=128,
  cosine, 100 queries, k=10, seed 42. Top-10 id mismatches: 0 of 1000.
- This is a micro-benchmark from the commit message, not one of the 1000-query tables
  in `docs/benchmarks.md`.

**Neighbour-heuristic recall lift (heuristic 0 vs 1), synthetic 100k, cosine.**
(source: bench/results/results.csv, label "Neighbour selection ablation (heuristic 0 vs 1), synthetic 100k, cosine")
(source: docs/benchmarks.md, section "Neighbour selection ablation (heuristic 0 vs 1), synthetic 100k, cosine")

| ef_search | heuristic 0 (simple) recall@10 | QPS | heuristic 1 (paper heuristic) recall@10 | QPS | recall lift | QPS ratio (h1 / h0) |
|---|---|---|---|---|---|---|
| 50 | 0.8890 (88.90%) | 16743.2 | 0.9830 (98.30%) | 14750.5 | +9.40 points (98.30 - 88.90) | 0.881 (14750.5 / 16743.2) |
| 100 | 0.9288 (92.88%) | 11113.3 | 0.9988 (99.88%) | 10278.7 | +7.00 points (99.88 - 92.88) | 0.925 (10278.7 / 11113.3) |

Build time for the same ablation: heuristic 0 9.4327 s, heuristic 1 15.6810 s
(source: bench/results/results.csv, label "Neighbour selection ablation (heuristic 0 vs 1), synthetic 100k, cosine", ef_search 50, heuristic 0 and 1, column build_s).
The heuristic costs QPS and build time for the recall it buys.

---

## 4. Other quotable figures

### 4a. M ablation, synthetic 100k, cosine
(source: bench/results/results.csv, label "M ablation, synthetic 100k, cosine")
(source: docs/benchmarks.md, section "M ablation, synthetic 100k, cosine")

| M | ef_search 50 recall@10 | QPS | ef_search 100 recall@10 | QPS | build s | bytes/vec |
|---|---|---|---|---|---|---|
| 8 | 0.8893 (88.93%) | 20492.2 | 0.9701 (97.01%) | 12715.6 | 10.2916 | 610.2 |
| 16 | 0.9830 (98.30%) | 14701.5 | 0.9988 (99.88%) | 10022.4 | 15.7364 | 673.5 |
| 32 | 0.9986 (99.86%) | 11901.4 | 0.9999 (99.99%) | 9104.1 | 32.6073 | 801.2 |

This is synthetic data. The M=16 row from the synthetic ef_search sweep is a separate run
with slightly different QPS (14721.4 at ef 50; source: docs/benchmarks.md, section "ef_search sweep, synthetic 100k, cosine").

### 4b. Scaling, synthetic cosine (Flat vs HNSW, QPS)
(source: docs/benchmarks.md, sections "Scaling, synthetic n=10000, cosine", "Scaling, synthetic n=50000, cosine", "Scaling, synthetic n=100000, cosine")
(source: bench/results/results.csv, labels "Scaling, synthetic n=10000, cosine", "Scaling, synthetic n=50000, cosine", "Scaling, synthetic n=100000, cosine")

| n | Flat QPS (recall 1.0000) | HNSW ef 50 recall@10 / QPS | HNSW ef 100 recall@10 / QPS |
|---|---|---|---|
| 10,000 | 5618.7 | 1.0000 / 43320.0 | 1.0000 / 25975.8 |
| 50,000 | 1139.9 | 0.9979 / 24910.2 | 0.9999 / 17521.7 |
| 100,000 | 569.5 | 0.9830 / 14832.9 | 0.9988 / 10180.8 |

### 4c. Build time and bytes per vector
(source: bench/results/results.csv, columns build_s, inserts_per_s, bytes_per_vector)

- SIFT 100k, HNSW M=16, ef_construction=200: build 18.9043 s, 5289.8 inserts/s, 673.5 bytes/vector
  (source: bench/results/results.csv, label "ef_search sweep, SIFT 100k, L2", ef_search 50).
  The markdown table shows 18.90 s and 673 bytes/vec (source: docs/benchmarks.md, section "ef_search sweep, SIFT 100k, L2").
- SIFT 100k, Flat: build 0.0052 s, 512 bytes/vector (source: bench/results/results.csv, label "Flat, SIFT 100k, L2", ef_search n/a, flat row).
- Synthetic build times at n = 10k / 50k / 100k (HNSW): 1.3584 s / 6.5742 s / 15.6078 s
  (source: bench/results/results.csv, labels "Scaling, synthetic n=10000, cosine", "Scaling, synthetic n=50000, cosine", "Scaling, synthetic n=100000, cosine", ef_search 50).
- Memory: HNSW RSS delta 16.4 MB for SIFT 100k vs 48.9 MB for Flat (source: docs/benchmarks.md, section "ef_search sweep, SIFT 100k, L2" and "Flat, SIFT 100k, L2").

### 4d. WASM vs native (SIFT 100k, L2, Node)
(source: docs/benchmarks.md, section "WASM vs native"; WASM numbers from section "Speed, SIFT 100k, L2, Node")

| index | ef_search | native QPS | WASM QPS | slowdown (native / WASM) | WASM SIMD QPS | slowdown (SIMD) |
|---|---|---|---|---|---|---|
| flat | - | 545.6 | 238.3 | 2.29x (545.6 / 238.3) | 401.3 | 1.36x (545.6 / 401.3) |
| hnsw | 50 | 14038.8 | 7605.9 | 1.85x (14038.8 / 7605.9) | 9635.6 | 1.46x (14038.8 / 9635.6) |
| hnsw | 100 | 8117.3 | 4631.0 | 1.75x (8117.3 / 4631.0) | 5672.2 | 1.43x (8117.3 / 5672.2) |
| hnsw build (s) | - | 18.90 | 32.04 | 1.70x (32.04 / 18.90) | 24.61 | 1.30x (24.61 / 18.90) |

Caveat (from the doc): the WASM numbers go through `Collection` and the JS wrapper,
so the ratio overstates pure-engine cost. Single run per row; Node v26.14.0.
The WASM HNSW build row uses the same native build time as the ef sweep.

### 4e. Browser scale test (Chrome, built-in browser, dim 384, k=5)
(source: docs/benchmarks.md, section "Browser demo (Chrome, built-in browser)", subsection "Per-query times" and "Scale test build times (scale-up only, n vectors added)")

Build times when random distractors are added:

| n random vectors (added to 44 chunks) | Flat build | HNSW build |
|---|---|---|
| 10,000 | 15 ms | 7.8 s |
| 50,000 | 109 ms | 74.8 s |

100k was not run; the 50k HNSW build exceeded 60 s (source: docs/benchmarks.md, section "Scale test build times (scale-up only, n vectors added)").

Per-query results (one session, one query set per row):

| index size | query | embed | Flat | HNSW | recall@5 |
|---|---|---|---|---|---|
| 44 chunks | A | 18 ms | 0.020 ms | 0.032 ms | 100% |
| 10,044 | A | 15 ms | 1.577 ms | 0.207 ms | 60% |
| 10,044 | B | 27 ms | 1.700 ms | 0.201 ms | 80% |
| 10,044 | C | 23 ms | 1.818 ms | 0.213 ms | 100% |
| 50,044 | A | 24 ms | 6.160 ms | 0.204 ms | 0% |
| 50,044 | B | 21 ms | 7.580 ms | 0.254 ms | 80% |
| 50,044 | C | 26 ms | 7.440 ms | 0.213 ms | 100% |

**Poor HNSW recall at 50k random distractors (reported as measured).** Query A gets
0% recall@5 at 50,044 chunks, so the only real match was missed. The doc gives this
explanation: "the true neighbours of a weak-match query are near-ties with random
vectors in 384 dimensions, which is a hard case for HNSW at efSearch=50". It also says
"Random vectors have no cluster structure, so this says little about real corpora."
This is one session, and recall@5 here is HNSW against Flat in the same index.

---

## 5. Links

- Repo: https://github.com/yash-vrdhan/lattice (source: README.md, CI badge link)
- Demo: https://yash-vrdhan.github.io/lattice/ (source: README.md). Live only after
  GitHub Pages is enabled for the repo. Not verified live: the browser run used a local
  `python3 -m http.server` (source: docs/benchmarks.md, section "Browser demo (Chrome, built-in browser)").
- Benchmarks doc: docs/benchmarks.md (https://github.com/yash-vrdhan/lattice/blob/main/docs/benchmarks.md)
- Chart: docs/img/recall_qps_SIFT1M_n100000_d128_l2.png (file exists in the repo; the
  image itself was not opened for this check)

---

## Claims I cannot support

Not measured, or not present in the allowed sources:

1. **"[N] tests started failing" after moving to Catch2** (spec Post 2 template). Not true:
   every test passed after the port. Use the reproduced finding in section 3 instead.
2. (Resolved) Plain-assert finding and deliberate-break check: reproduced in section 3.
3. (Resolved) Post templates: section 7 now uses the spec's Post 1 and Post 2 templates.
4. **Disk size, MB per 100k x 384d** (SPEC section 5, "Disk size"). NOT MEASURED. No
   BinaryStorage file size appears in the results.
5. **Browser p50 and p95 latency** (SPEC section 5, "Latency p50/p95 native and
   browser"). NOT MEASURED for the browser. The browser table reports means only.
6. **"No document text leaves the device"** (SPEC T11, README wording). Partly checked
   only. The doc says every request in the page's network log was a body-less GET,
   but Transformers.js model fetches were not captured by the hook.
7. **Live demo at the GitHub Pages URL.** NOT MEASURED. Pages is not enabled and the
   browser run used a local server.
8. **Browser search at 100k or more.** NOT MEASURED. The doc drops 100k for the demo.
9. **Real-corpus recall in the browser.** NOT MEASURED. The scale test uses random
   distractors, and the doc says it "says little about real corpora".
10. **Beats FAISS or hnswlib.** NOT MEASURED. Nothing was compared against them.
11. **"First", "fastest", "production-ready"** (SPEC section 2). Not claimed in any
    figure, and nothing in the results supports them.
12. **Dot-product metric speed or recall.** NOT MEASURED. Only cosine and L2 appear.
13. **Multi-threaded throughput.** NOT MEASURED. All numbers are single-threaded.
14. **Quantization, hybrid search, deletes in HNSW.** NOT MEASURED. Out of scope in the spec.

---

## 7. Drafts (spec section 8 templates, brackets filled from sections 2 to 4)

Write the final post in your own voice; these only show which number goes where.

### Draft Post 1

> I built a vector search engine from scratch in C++ to understand what sits under RAG.
>
> Lattice: exact search + HNSW, binary persistence, and a WebAssembly build that runs in the browser.
>
> What I measured (SIFT, 100,000 vectors, 128 dimensions, single thread, Apple M2):
> - HNSW: 98.4% recall@10 at 14,039 queries/sec
> - Exact search: 100% recall at 546 queries/sec
> - That is 25.7x faster at 98.4% recall
> - WASM: 91 KB gzipped; demo search 0.2 ms over 50,044 vectors
>
> The surprise: in the browser demo, embedding the query takes 21 to 26 ms and searching takes about 0.2 ms. Retrieval was not the bottleneck; embedding was.
>
> At work I cut RAG time-to-first-token from ~14s to 5-6s. This project is me going one layer down to see the recall versus latency trade-off up close.
>
> Not claiming it beats FAISS or hnswlib. It does not need to. Next: SIMD, deletes, metadata filtering benchmarks.
>
> Demo: https://yash-vrdhan.github.io/lattice/
> Code and method: https://github.com/yash-vrdhan/lattice
>
> What would you want from a tiny in-browser vector index?
>
> #RAG #VectorSearch #CPlusPlus #WebAssembly #AIEngineering

Sources: 98.4% = 0.9844 and 14,039 = 14038.8 QPS (results.csv, "ef_search sweep, SIFT 100k, L2", ef 50);
546 = 545.6 QPS flat (same label); 25.7x = 14038.8 / 545.6; 91 KB = 93462 bytes gzip -9 of
`lattice.wasm` (docs/benchmarks.md, "Size"); 0.2 ms = HNSW 0.204 / 0.254 / 0.213 ms and embed
21 / 24 / 26 ms over 50,044 vectors, efSearch 50, k=5 (docs/benchmarks.md, "Per-query times").
The 50,044-vector index is 44 real chunks plus 50,000 random distractors; say "with 50k
synthetic distractors" if you quote it, and note HNSW recall there was 0% / 80% / 100% for
the three queries. "Metadata filtering" is implemented but not benchmarked, hence
"metadata filtering benchmarks" in the Next line. Remove the demo line until Pages is live.

### Draft Post 2

> My tests passed. They were not testing anything.
>
> Building Lattice I found my C++ asserts vanish in Release builds (NDEBUG). I changed a check to something deliberately wrong: the Release build still passed 5 of 5, and only Debug caught it. After moving to Catch2, the same deliberate break fails in Release too.
>
> Two more fixes that mattered: scoring into a bounded top-k heap and copying metadata only for the winners made exact search 6.6x faster (11.8 ms to 1.8 ms per query on 100k vectors), and the HNSW paper's neighbour-selection heuristic lifted recall@10 from 88.9% to 98.3% at the same search effort (ef_search 50, synthetic 100k).
>
> Lessons: [1], [2], [3].
> https://github.com/yash-vrdhan/lattice

Sources: section 3 of this file (assert reproduction; T5 commit 20f2897 for 11.792 / 1.788 ms,
6.6x; results.csv "Neighbour selection ablation" ef 50 for 0.8890 / 0.9830). The heuristic
cost 11.9% QPS and 6.2 s more build time; mention it if you want the trade-off visible.
The lessons are yours to write.

---

## Summary of figures to verify before posting

- 545.6 vs 545.3 flat baseline on SIFT (both are in the md; 545.6 is the one used in README and WASM)
- Demo embed timing is a single call; search times are means
- The 6.6x T5 speedup comes from a 100-query micro-benchmark in a commit message, not from the 1000-query harness
