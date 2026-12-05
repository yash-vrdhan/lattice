// Micro-benchmark for T5: the old flat search algorithm (copied below from
// the pre-T5 FlatSearch) versus the current Collection::search on identical
// data. Single-threaded.
//
//   flat_micro [--n N] [--dim D] [--nq Q] [--k K] [--seed S]

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include <lattice/collection.hpp>
#include <lattice/distance/cosine_similarity.hpp>

#ifndef LATTICE_BENCH_BUILD_TYPE
#define LATTICE_BENCH_BUILD_TYPE "unknown"
#endif

using namespace lattice;

namespace {

// ---- OLD algorithm, verbatim from the pre-T5 src/search/flat_search.cpp ----
// (the Metadata filter is empty here, so matchesFilter always returns true)

bool matchesFilter(const Metadata& doc_meta, const Metadata& filter) {
    if (filter.empty()) {
        return true;
    }
    for (const auto& [key, value] : filter) {
        auto it = doc_meta.find(key);
        if (it == doc_meta.end() || it->second != value) {
            return false;
        }
    }
    return true;
}

std::vector<SearchResult> oldFlatSearch(const DistanceMetric& metric,
                                        const std::vector<Document>& documents,
                                        const std::vector<float>& query,
                                        std::size_t top_k,
                                        const Metadata& filter = {}) {
    std::vector<SearchResult> results;

    if (documents.empty() || top_k == 0) {
        return results;
    }

    results.reserve(documents.size());

    for (const auto& document : documents) {
        if (!matchesFilter(document.metadata, filter)) {
            continue;
        }

        results.push_back(SearchResult{
            document.id,
            metric.compute(document.embedding, query),
            document.metadata,
        });
    }

    if (results.empty()) {
        return results;
    }

    const auto result_count = std::min(top_k, results.size());
    const bool is_similarity = metric.isSimilarity();

    std::partial_sort(
        results.begin(),
        results.begin() + static_cast<std::ptrdiff_t>(result_count),
        results.end(),
        [is_similarity](const SearchResult& lhs, const SearchResult& rhs) {
            if (is_similarity) {
                return lhs.score > rhs.score;
            }
            return lhs.score < rhs.score;
        });
    results.resize(result_count);

    return results;
}
// ---------------------------------------------------------------------------

using Clock = std::chrono::steady_clock;

double medianMs(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 == 1 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

std::string cpuModel() {
    std::string out;
#ifdef __APPLE__
    if (FILE* p = popen("sysctl -n machdep.cpu.brand_string 2>/dev/null", "r")) {
        char buf[256];
        if (std::fgets(buf, sizeof(buf), p) != nullptr) {
            out = buf;
        }
        pclose(p);
    }
#elif defined(__linux__)
    if (FILE* p = popen("grep -m1 'model name' /proc/cpuinfo 2>/dev/null | cut -d: -f2", "r")) {
        char buf[256];
        if (std::fgets(buf, sizeof(buf), p) != nullptr) {
            out = buf;
        }
        pclose(p);
    }
#endif
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
        out.pop_back();
    }
    return out.empty() ? "unknown" : out;
}

}  // namespace

int main(int argc, char** argv) {
    std::size_t n = 100000;
    std::size_t dim = 128;
    std::size_t nq = 100;
    std::size_t k = 10;
    unsigned seed = 42;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        const auto v = static_cast<std::size_t>(std::strtoull(argv[i + 1], nullptr, 10));
        if (a == "--n") n = v;
        else if (a == "--dim") dim = v;
        else if (a == "--nq") nq = v;
        else if (a == "--k") k = v;
        else if (a == "--seed") seed = static_cast<unsigned>(v);
        else { std::fprintf(stderr, "unknown flag %s\n", a.c_str()); return 2; }
    }

    std::printf("flat_micro: old flat search vs new Collection::search\n");
    std::printf("cpu:      %s\n", cpuModel().c_str());
    std::printf("compiler: %s\n", __VERSION__);
    std::printf("build:    %s, single-threaded\n", LATTICE_BENCH_BUILD_TYPE);
    std::printf("data:     n=%zu dim=%zu metric=cosine queries=%zu k=%zu seed=%u, 2 metadata entries/doc\n",
                n, dim, nq, k, seed);

    std::mt19937 rng(seed);
    std::normal_distribution<float> gauss(0.0F, 1.0F);
    auto randomVec = [&]() {
        std::vector<float> v(dim);
        for (auto& x : v) x = gauss(rng);
        return v;
    };

    std::vector<Document> docs;
    docs.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        docs.push_back({"doc-" + std::to_string(i), randomVec(),
                        {{"category", "cat-" + std::to_string(i % 10)},
                         {"source", "src-" + std::to_string(i % 7)}}});
    }
    std::vector<std::vector<float>> queries;
    for (std::size_t i = 0; i < nq; ++i) queries.push_back(randomVec());

    CosineSimilarity cosine;
    Collection collection(std::make_shared<CosineSimilarity>());
    collection.insertBatch(docs);  // copy: `docs` stays as the old path's input

    // Warm-up (not timed).
    (void)oldFlatSearch(cosine, docs, queries[0], k);
    (void)collection.search(queries[0], k);

    std::vector<double> old_ms, new_ms;
    std::size_t mismatches = 0;
    std::size_t compared = 0;
    for (const auto& q : queries) {
        auto t0 = Clock::now();
        const auto old_res = oldFlatSearch(cosine, docs, q, k);
        auto t1 = Clock::now();
        const auto new_res = collection.search(q, k);
        auto t2 = Clock::now();
        old_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        new_ms.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());

        const std::size_t m = std::min(old_res.size(), new_res.size());
        for (std::size_t i = 0; i < m; ++i, ++compared) {
            if (old_res[i].id != new_res[i].id) ++mismatches;
        }
        mismatches += std::max(old_res.size(), new_res.size()) - m;
    }

    const double old_med = medianMs(old_ms);
    const double new_med = medianMs(new_ms);
    std::printf("old (SearchResult per doc + partial_sort): median %.3f ms/query\n", old_med);
    std::printf("new (Collection::search, flat engine):     median %.3f ms/query\n", new_med);
    std::printf("speedup: %.1fx\n", old_med / new_med);
    std::printf("top-%zu id mismatches (position-wise, ties acceptable): %zu of %zu\n", k,
                mismatches, compared);
    return 0;
}
