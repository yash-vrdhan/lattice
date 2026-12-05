#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <lattice/collection.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>
#include <lattice/search/flat_search.hpp>
#include <lattice/search/hnsw_search.hpp>

#include "test_util.hpp"

using lattice::Hit;
using lattice::HnswParams;
using lattice::HnswSearch;
using lattice::MetricType;

namespace {

constexpr std::size_t kDim = 16;

void addAll(lattice::SearchEngine& engine, const std::vector<float>& data, std::size_t dim) {
    const std::size_t n = data.size() / dim;
    for (std::size_t i = 0; i < n; ++i) {
        engine.add(i, data.data() + i * dim, dim);
    }
}

}  // namespace

TEST_CASE("hnsw rejects dot product and bad parameters", "[hnsw]") {
    CHECK_THROWS_AS(HnswSearch(MetricType::DotProduct), std::invalid_argument);
    HnswParams p;
    p.M = 1;
    CHECK_THROWS_AS(HnswSearch(MetricType::Cosine, p), std::invalid_argument);
    p = {};
    p.ef_construction = 0;
    CHECK_THROWS_AS(HnswSearch(MetricType::Cosine, p), std::invalid_argument);
    HnswSearch ok(MetricType::Euclidean);
    CHECK_THROWS_AS(ok.setEfSearch(0), std::invalid_argument);
}

TEST_CASE("hnsw edge cases", "[hnsw]") {
    const auto data = lattice_test::clusteredData(20, kDim, 4, 0.3F, 1, true);
    HnswSearch engine(MetricType::Cosine);

    SECTION("empty index") {
        CHECK(engine.size() == 0);
        CHECK(engine.dimension() == 0);
        CHECK(engine.search(data.data(), kDim, 5).empty());
        CHECK(engine.maxLevel() == 0);
    }

    addAll(engine, data, kDim);
    CHECK(engine.size() == 20);
    CHECK(engine.dimension() == kDim);

    SECTION("k == 0") { CHECK(engine.search(data.data(), kDim, 0).empty()); }

    SECTION("k > n returns n results, best first") {
        const auto hits = engine.search(data.data(), kDim, 100);
        REQUIRE(hits.size() == 20);
        CHECK(hits.front().slot == 0);
        for (std::size_t i = 1; i < hits.size(); ++i) {
            CHECK(hits[i - 1].score >= hits[i].score);
        }
    }

    SECTION("dimension mismatch") {
        CHECK_THROWS_AS(engine.search(data.data(), kDim - 1, 3), std::invalid_argument);
        CHECK_THROWS_AS(engine.add(20, data.data(), kDim + 1), std::invalid_argument);
        CHECK_THROWS_AS(engine.add(5, data.data(), kDim), std::invalid_argument);  // slot != size()
    }

    SECTION("vector accessor") {
        CHECK(engine.vector(3)[0] == data[3 * kDim]);
        CHECK_THROWS_AS(engine.vector(20), std::out_of_range);
    }

    SECTION("clear empties and allows reuse with identical results") {
        const auto before = engine.search(data.data(), kDim, 5);
        engine.clear();
        CHECK(engine.size() == 0);
        CHECK(engine.search(data.data(), kDim, 5).empty());
        addAll(engine, data, kDim);
        const auto after = engine.search(data.data(), kDim, 5);
        REQUIRE(before.size() == after.size());
        for (std::size_t i = 0; i < before.size(); ++i) {
            CHECK(before[i].slot == after[i].slot);
            CHECK(before[i].score == after[i].score);
        }
    }
}

TEST_CASE("hnsw is insert-only", "[hnsw]") {
    const auto data = lattice_test::clusteredData(5, kDim, 2, 0.3F, 2, true);
    HnswSearch engine(MetricType::Cosine);
    addAll(engine, data, kDim);
    CHECK_THROWS_AS(engine.update(0, data.data(), kDim), std::logic_error);
    CHECK_THROWS_AS(engine.removeSwap(0), std::logic_error);
    try {
        engine.removeSwap(0);
    } catch (const std::logic_error& e) {
        CHECK(std::string(e.what()).find("insert-only") != std::string::npos);
    }
}

TEST_CASE("hnsw is deterministic for a fixed seed", "[hnsw]") {
    const auto data = lattice_test::clusteredData(1500, kDim, 10, 0.3F, 3, false);
    const auto queries = lattice_test::clusteredData(20, kDim, 10, 0.3F, 4, false);

    for (const bool heuristic : {true, false}) {
        HnswParams p;
        p.M = 8;
        p.ef_construction = 64;
        p.heuristic = heuristic;
        HnswSearch a(MetricType::Euclidean, p);
        HnswSearch b(MetricType::Euclidean, p);
        addAll(a, data, kDim);
        addAll(b, data, kDim);
        CHECK(a.maxLevel() == b.maxLevel());
        CHECK(a.memoryBytes() == b.memoryBytes());
        for (std::size_t qi = 0; qi < 20; ++qi) {
            const auto ha = a.search(queries.data() + qi * kDim, kDim, 10);
            const auto hb = b.search(queries.data() + qi * kDim, kDim, 10);
            REQUIRE(ha.size() == hb.size());
            for (std::size_t i = 0; i < ha.size(); ++i) {
                CHECK(ha[i].slot == hb[i].slot);
                CHECK(ha[i].score == hb[i].score);
            }
        }
    }
}

TEST_CASE("hnsw filter", "[hnsw]") {
    const auto data = lattice_test::clusteredData(600, kDim, 6, 0.3F, 5, true);
    HnswSearch engine(MetricType::Cosine);
    addAll(engine, data, kDim);

    SECTION("only matching slots are returned") {
        const lattice::SlotFilter even = [](std::size_t slot) { return slot % 2 == 0; };
        const auto hits = engine.search(data.data() + 7 * kDim, kDim, 10, 100, &even);
        REQUIRE(hits.size() == 10);
        for (const Hit& h : hits) {
            CHECK(h.slot % 2 == 0);
        }
    }

    SECTION("k larger than the number of matches returns fewer") {
        const lattice::SlotFilter few = [](std::size_t slot) { return slot < 3; };
        const auto hits = engine.search(data.data(), kDim, 10, 50, &few);
        CHECK(hits.size() == 3);
        for (const Hit& h : hits) {
            CHECK(h.slot < 3);
        }
    }

    SECTION("filter matching nothing") {
        const lattice::SlotFilter none = [](std::size_t) { return false; };
        CHECK(engine.search(data.data(), kDim, 5, &none).empty());
    }
}

TEST_CASE("hnsw with ef >= n is exact", "[hnsw]") {
    const auto data = lattice_test::clusteredData(80, kDim, 4, 0.3F, 6, false);
    HnswSearch hnsw(MetricType::Euclidean);
    lattice::FlatSearch flat(MetricType::Euclidean);
    addAll(hnsw, data, kDim);
    addAll(flat, data, kDim);
    const auto q = lattice_test::clusteredData(5, kDim, 4, 0.3F, 8, false);
    for (std::size_t qi = 0; qi < 5; ++qi) {
        const auto h = hnsw.search(q.data() + qi * kDim, kDim, 10, 200);
        const auto f = flat.search(q.data() + qi * kDim, kDim, 10);
        REQUIRE(h.size() == f.size());
        for (std::size_t i = 0; i < h.size(); ++i) {
            CHECK(h[i].slot == f[i].slot);
            CHECK(h[i].score == Catch::Approx(f[i].score));
        }
    }
}

TEST_CASE("hnsw ef_search accessors and memory accounting", "[hnsw]") {
    HnswSearch engine(MetricType::Cosine);
    CHECK(engine.efSearch() == 50);
    engine.setEfSearch(123);
    CHECK(engine.efSearch() == 123);
    CHECK(engine.params().ef_search == 123);

    const std::size_t empty_bytes = engine.memoryBytes();
    const auto data = lattice_test::clusteredData(200, kDim, 4, 0.3F, 9, true);
    addAll(engine, data, kDim);
    CHECK(engine.memoryBytes() > empty_bytes + 200 * kDim * sizeof(float));
}

TEST_CASE("collection with an hnsw index", "[hnsw][collection]") {
    lattice::IndexConfig cfg;
    cfg.type = lattice::IndexType::Hnsw;
    cfg.hnsw.M = 8;
    cfg.hnsw.ef_construction = 50;

    SECTION("dot product collections cannot use hnsw") {
        CHECK_THROWS_AS(
            lattice::Collection(std::make_shared<lattice::DotProductDistance>(), cfg),
            std::invalid_argument);
    }

    lattice::Collection col(std::make_shared<lattice::CosineSimilarity>(), cfg);
    col.insert({"a", {1.0F, 0.0F}, {{"tag", "x"}}});
    col.insert({"b", {0.0F, 1.0F}, {{"tag", "y"}}});
    col.insert({"c", {1.0F, 1.0F}, {{"tag", "x"}}});

    SECTION("search and filter") {
        const auto res = col.search({1.0F, 0.1F}, 3);
        REQUIRE(res.size() == 3);
        CHECK(res[0].id == "a");
        const auto filtered = col.search({0.0F, 1.0F}, 3, {{"tag", "x"}});
        REQUIRE(filtered.size() == 2);
        CHECK(filtered[0].id == "c");
    }

    SECTION("setEfSearch forwards and is recorded") {
        col.setEfSearch(7);
        CHECK(col.indexConfig().hnsw.ef_search == 7);
    }

    SECTION("remove is not supported") {
        CHECK_THROWS_AS(col.remove("a"), std::logic_error);
        CHECK(col.size() == 3);
    }

    SECTION("update: metadata-only is allowed, changing the embedding throws") {
        col.update({"a", {5.0F, 0.0F}, {{"tag", "z"}}});  // same direction, scaled
        CHECK(col.find("a")->metadata.at("tag") == "z");
        CHECK_THROWS_AS(col.update({"a", {0.0F, 1.0F}, {{"tag", "z"}}}), std::logic_error);
    }
}
