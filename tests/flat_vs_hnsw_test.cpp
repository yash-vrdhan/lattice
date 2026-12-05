#include <algorithm>
#include <cstddef>
#include <iostream>
#include <unordered_set>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <lattice/search/flat_search.hpp>
#include <lattice/search/hnsw_search.hpp>

#include "test_util.hpp"

using lattice::FlatSearch;
using lattice::HnswParams;
using lattice::HnswSearch;
using lattice::MetricType;

namespace {

#ifdef NDEBUG
constexpr std::size_t kN = 10000;  // release: the figure that counts
#else
constexpr std::size_t kN = 3000;  // debug/sanitizer builds: keep runtime sane
#endif
constexpr std::size_t kDim = 64;
constexpr std::size_t kQueries = 200;
constexpr std::size_t kK = 10;

double recallAt(const FlatSearch& flat, const HnswSearch& hnsw, const std::vector<float>& queries,
                std::size_t ef) {
    std::size_t found = 0;
    for (std::size_t qi = 0; qi < kQueries; ++qi) {
        const float* q = queries.data() + qi * kDim;
        std::unordered_set<std::size_t> truth;
        for (const auto& h : flat.search(q, kDim, kK)) {
            truth.insert(h.slot);
        }
        for (const auto& h : hnsw.search(q, kDim, kK, ef)) {
            found += truth.count(h.slot);
        }
    }
    return static_cast<double>(found) / static_cast<double>(kQueries * kK);
}

struct Recalls {
    double ef10, ef50, ef100, ef200;
};

Recalls measure(MetricType metric, bool heuristic) {
    const bool cosine = metric == MetricType::Cosine;
    const auto base = lattice_test::clusteredData(kN, kDim, 50, 0.6F, 11, cosine);
    const auto queries = lattice_test::clusteredData(kQueries, kDim, 50, 0.6F, 12, cosine);

    HnswParams p;
    p.heuristic = heuristic;
    FlatSearch flat(metric);
    HnswSearch hnsw(metric, p);
    for (std::size_t i = 0; i < kN; ++i) {
        flat.add(i, base.data() + i * kDim, kDim);
        hnsw.add(i, base.data() + i * kDim, kDim);
    }
    const Recalls r{recallAt(flat, hnsw, queries, 10), recallAt(flat, hnsw, queries, 50),
                    recallAt(flat, hnsw, queries, 100), recallAt(flat, hnsw, queries, 200)};
    std::cout << "[recall@10] n=" << kN << " dim=" << kDim << " metric="
              << (cosine ? "cosine" : "euclidean") << " heuristic=" << (heuristic ? "on" : "off")
              << " M=16 efC=200: ef10=" << r.ef10 << " ef50=" << r.ef50 << " ef100=" << r.ef100
              << " ef200=" << r.ef200 << std::endl;
    return r;
}

}  // namespace

TEST_CASE("hnsw recall vs flat on clustered data", "[hnsw][recall]") {
    for (const MetricType metric : {MetricType::Cosine, MetricType::Euclidean}) {
        const Recalls on = measure(metric, true);
        const Recalls off = measure(metric, false);
        CHECK(on.ef100 >= 0.90);
        CHECK(on.ef200 >= on.ef10);
        CHECK(off.ef100 >= 0.50);  // simple selection is reported, not gated at 0.90
    }
}

TEST_CASE("hnsw top-1 matches flat for in-set queries", "[hnsw][recall]") {
    const auto base = lattice_test::clusteredData(2000, kDim, 20, 0.35F, 13, true);
    FlatSearch flat(MetricType::Cosine);
    HnswSearch hnsw(MetricType::Cosine);
    for (std::size_t i = 0; i < 2000; ++i) {
        flat.add(i, base.data() + i * kDim, kDim);
        hnsw.add(i, base.data() + i * kDim, kDim);
    }
    for (std::size_t i = 0; i < 2000; i += 37) {
        const auto h = hnsw.search(base.data() + i * kDim, kDim, 1, 100);
        REQUIRE(h.size() == 1);
        CHECK(h[0].slot == i);
    }
}
