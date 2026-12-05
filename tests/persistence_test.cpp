#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <lattice/lattice.hpp>

#include "test_util.hpp"

using lattice::Collection;
using lattice::IndexConfig;
using lattice::IndexType;
using lattice::MetricType;

namespace {

constexpr std::size_t kDim = 32;

std::shared_ptr<lattice::DistanceMetric> metricFor(MetricType m) {
    if (m == MetricType::Euclidean) {
        return std::make_shared<lattice::EuclideanDistance>();
    }
    return std::make_shared<lattice::CosineSimilarity>();
}

IndexConfig hnswConfig() {
    IndexConfig cfg;
    cfg.type = IndexType::Hnsw;
    cfg.hnsw.M = 12;
    cfg.hnsw.ef_construction = 80;
    cfg.hnsw.ef_search = 64;
    cfg.hnsw.seed = 1234;
    cfg.hnsw.heuristic = false;
    return cfg;
}

void fill(Collection& col, std::size_t n, unsigned seed) {
    const auto data = lattice_test::clusteredData(n, kDim, 8, 0.4F, seed, false);
    std::vector<lattice::Document> docs;
    docs.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        docs.push_back({"doc-" + std::to_string(i),
                        std::vector<float>(data.begin() + static_cast<std::ptrdiff_t>(i * kDim),
                                           data.begin() + static_cast<std::ptrdiff_t>((i + 1) * kDim)),
                        {{"parity", i % 2 == 0 ? "even" : "odd"}}});
    }
    col.insertBatch(std::move(docs));
}

void requireSameResults(const Collection& a, const Collection& b, unsigned query_seed) {
    const auto queries = lattice_test::clusteredData(25, kDim, 8, 0.4F, query_seed, false);
    for (std::size_t qi = 0; qi < 25; ++qi) {
        const std::vector<float> q(queries.begin() + static_cast<std::ptrdiff_t>(qi * kDim),
                                   queries.begin() + static_cast<std::ptrdiff_t>((qi + 1) * kDim));
        const auto ra = a.search(q, 10);
        const auto rb = b.search(q, 10);
        REQUIRE(ra.size() == rb.size());
        for (std::size_t i = 0; i < ra.size(); ++i) {
            CHECK(ra[i].id == rb[i].id);
            CHECK(ra[i].score == rb[i].score);
        }
    }
}

}  // namespace

TEST_CASE("collection round trip: save/load and serialize/deserialize", "[persistence]") {
    for (const bool hnsw : {false, true}) {
        for (const MetricType metric : {MetricType::Cosine, MetricType::Euclidean}) {
            INFO("hnsw=" << hnsw << " metric=" << static_cast<int>(metric));
            IndexConfig cfg = hnsw ? hnswConfig() : IndexConfig{};
            Collection original(metricFor(metric), cfg);
            fill(original, 600, 21);

            lattice::BinaryStorage storage;

            SECTION("serialize/deserialize") {
                const auto bytes = original.serialize(storage);
                Collection restored(metricFor(metric), cfg);
                restored.deserialize(storage, bytes);
                REQUIRE(restored.size() == original.size());
                requireSameResults(original, restored, 22);
                // The stored vectors survive bit-exactly (cosine: normalized form).
                CHECK(restored.find("doc-5")->embedding == original.find("doc-5")->embedding);
            }

            SECTION("save/load") {
                lattice_test::TempFile file(std::string("roundtrip_") + (hnsw ? "h" : "f") +
                                            std::to_string(static_cast<int>(metric)) + ".bin");
                original.save(storage, file.str());
                Collection restored(metricFor(metric), cfg);
                restored.load(storage, file.str());
                REQUIRE(restored.size() == original.size());
                requireSameResults(original, restored, 23);
            }

            SECTION("filtered search survives the round trip") {
                const auto bytes = original.serialize(storage);
                Collection restored(metricFor(metric), cfg);
                restored.deserialize(storage, bytes);
                const std::vector<float> q(kDim, 0.25F);
                const auto ra = original.search(q, 5, {{"parity", "odd"}});
                const auto rb = restored.search(q, 5, {{"parity", "odd"}});
                REQUIRE(ra.size() == rb.size());
                for (std::size_t i = 0; i < ra.size(); ++i) {
                    CHECK(ra[i].id == rb[i].id);
                    CHECK(ra[i].score == rb[i].score);
                }
            }
        }
    }
}

TEST_CASE("hnsw rebuild time on load (10k vectors)", "[persistence][rebuild]") {
#ifdef NDEBUG
    constexpr std::size_t n = 10000;
#else
    constexpr std::size_t n = 2000;
#endif
    IndexConfig cfg;
    cfg.type = IndexType::Hnsw;
    Collection original(std::make_shared<lattice::CosineSimilarity>(), cfg);

    const auto t0 = std::chrono::steady_clock::now();
    fill(original, n, 31);
    const auto t1 = std::chrono::steady_clock::now();

    lattice::BinaryStorage storage;
    const auto bytes = original.serialize(storage);

    const auto t2 = std::chrono::steady_clock::now();
    Collection restored(std::make_shared<lattice::CosineSimilarity>(), cfg);
    restored.deserialize(storage, bytes);
    const auto t3 = std::chrono::steady_clock::now();

    const auto ms = [](auto a, auto b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
    };
    std::cout << "[rebuild] HNSW n=" << n << " dim=" << kDim << " M=16 efC=200: initial build "
              << ms(t0, t1) << " ms, deserialize+rebuild " << ms(t2, t3) << " ms, snapshot "
              << bytes.size() << " bytes" << std::endl;

    REQUIRE(restored.size() == n);
    requireSameResults(original, restored, 32);
}

TEST_CASE("database export persists metric and index config (v2)", "[persistence][db]") {
    lattice::Lattice db;
    db.createCollection("flat", std::make_shared<lattice::EuclideanDistance>());
    auto& h = db.createCollection("graph", std::make_shared<lattice::CosineSimilarity>(), hnswConfig());
    fill(h, 400, 41);
    h.setEfSearch(33);

    const auto bytes = db.exportDatabase();
    lattice::Lattice restored;
    restored.importDatabase(bytes);

    const auto& flat = restored.getCollection("flat");
    CHECK(flat.indexConfig().type == IndexType::Flat);
    CHECK(flat.metric().type() == MetricType::Euclidean);

    const auto& g = restored.getCollection("graph");
    const auto& cfg = g.indexConfig();
    CHECK(cfg.type == IndexType::Hnsw);
    CHECK(g.metric().type() == MetricType::Cosine);
    CHECK(cfg.hnsw.M == 12);
    CHECK(cfg.hnsw.ef_construction == 80);
    CHECK(cfg.hnsw.ef_search == 33);
    CHECK(cfg.hnsw.seed == 1234);
    CHECK_FALSE(cfg.hnsw.heuristic);
    REQUIRE(g.size() == 400);
    requireSameResults(db.getCollection("graph"), g, 42);
}

TEST_CASE("database import still reads the v1 format as Flat", "[persistence][db]") {
    // Hand-built v1 stream: magic, version 1, count, then per collection
    // name, metric, collection bytes (no index config).
    lattice::BinaryStorage storage;
    const std::vector<lattice::Document> docs = {
        {"a", {1.0F, 0.0F}, {{"k", "v"}}}, {"b", {0.0F, 1.0F}, {}}};
    const auto col_bytes = storage.serialize(docs);

    std::ostringstream out(std::ios::binary);
    const auto raw = [&out](const auto& v) {
        out.write(reinterpret_cast<const char*>(&v), sizeof(v));
    };
    out.write("LATD", 4);
    raw(std::uint32_t{1});
    raw(std::uint32_t{1});
    const std::string name = "old";
    raw(static_cast<std::uint32_t>(name.size()));
    out.write(name.data(), static_cast<std::streamsize>(name.size()));
    raw(static_cast<std::uint32_t>(MetricType::Cosine));
    raw(static_cast<std::uint32_t>(col_bytes.size()));
    out.write(reinterpret_cast<const char*>(col_bytes.data()),
              static_cast<std::streamsize>(col_bytes.size()));
    const std::string s = out.str();
    const std::vector<std::uint8_t> v1(s.begin(), s.end());

    lattice::Lattice db;
    db.importDatabase(v1);
    REQUIRE(db.hasCollection("old"));
    const auto& col = db.getCollection("old");
    CHECK(col.indexConfig().type == IndexType::Flat);
    CHECK(col.size() == 2);
    const auto res = col.search({0.0F, 1.0F}, 1);
    REQUIRE(res.size() == 1);
    CHECK(res[0].id == "b");

    // Re-exporting writes the current version, which also loads.
    lattice::Lattice again;
    again.importDatabase(db.exportDatabase());
    CHECK(again.getCollection("old").size() == 2);
}

TEST_CASE("database import rejects unknown versions", "[persistence][db]") {
    lattice::Lattice db;
    db.createCollection("x");
    auto bad_version = db.exportDatabase();
    const std::uint32_t v = 99;
    std::memcpy(bad_version.data() + 4, &v, sizeof(v));
    lattice::Lattice other;
    CHECK_THROWS_AS(other.importDatabase(bad_version), std::runtime_error);
}
