#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <lattice/collection.hpp>
#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>

using Catch::Approx;
using lattice::Collection;
using lattice::Document;
using lattice::MetricType;

namespace {

std::shared_ptr<lattice::DistanceMetric> makeMetric(MetricType type) {
    switch (type) {
        case MetricType::Cosine:
            return std::make_shared<lattice::CosineSimilarity>();
        case MetricType::Euclidean:
            return std::make_shared<lattice::EuclideanDistance>();
        case MetricType::DotProduct:
            return std::make_shared<lattice::DotProductDistance>();
    }
    return nullptr;
}

std::vector<float> randomVector(std::mt19937& rng, std::size_t dim) {
    std::normal_distribution<float> dist(0.0F, 1.0F);
    std::vector<float> v(dim);
    for (auto& x : v) {
        x = dist(rng);
    }
    return v;
}

// Naive reference: double precision, true metric on the raw (un-normalized)
// vectors, full sort. Returns (id, score) best first.
using Ranked = std::vector<std::pair<std::string, double>>;

Ranked reference(MetricType type, const std::vector<Document>& docs,
                 const std::vector<float>& q, std::size_t k,
                 const lattice::Metadata& filter = {}) {
    Ranked all;
    for (const auto& d : docs) {
        bool ok = true;
        for (const auto& [key, value] : filter) {
            const auto it = d.metadata.find(key);
            ok = ok && it != d.metadata.end() && it->second == value;
        }
        if (!ok) {
            continue;
        }
        double dot = 0.0, nd = 0.0, nq = 0.0, l2 = 0.0;
        for (std::size_t i = 0; i < q.size(); ++i) {
            const double a = d.embedding[i];
            const double b = q[i];
            dot += a * b;
            nd += a * a;
            nq += b * b;
            l2 += (a - b) * (a - b);
        }
        double score = dot;
        if (type == MetricType::Cosine) {
            score = dot / (std::sqrt(nd) * std::sqrt(nq));
        } else if (type == MetricType::Euclidean) {
            score = std::sqrt(l2);
        }
        all.emplace_back(d.id, score);
    }
    const bool lower_better = type == MetricType::Euclidean;
    std::stable_sort(all.begin(), all.end(), [lower_better](const auto& a, const auto& b) {
        return lower_better ? a.second < b.second : a.second > b.second;
    });
    all.resize(std::min(k, all.size()));
    return all;
}

// Scores must agree; ids must agree wherever the reference ordering is
// unambiguous (neighbouring scores differ by more than float noise).
void checkAgainstReference(const std::vector<lattice::SearchResult>& got, const Ranked& want) {
    REQUIRE(got.size() == want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        const double tol = 1e-4 * std::max(1.0, std::abs(want[i].second));
        CHECK(got[i].score == Approx(want[i].second).margin(tol));
        const bool tie_before = i > 0 && std::abs(want[i].second - want[i - 1].second) < 1e-4;
        const bool tie_after =
            i + 1 < want.size() && std::abs(want[i].second - want[i + 1].second) < 1e-4;
        if (!tie_before && !tie_after) {
            CHECK(got[i].id == want[i].first);
        }
    }
}

std::vector<Document> makeDocs(std::mt19937& rng, std::size_t n, std::size_t dim) {
    std::vector<Document> docs;
    for (std::size_t i = 0; i < n; ++i) {
        docs.push_back({"id-" + std::to_string(i), randomVector(rng, dim),
                        {{"group", std::to_string(i % 3)}, {"parity", i % 2 == 0 ? "even" : "odd"}}});
    }
    return docs;
}

const MetricType kMetrics[] = {MetricType::Cosine, MetricType::Euclidean, MetricType::DotProduct};

}  // namespace

TEST_CASE("cosine collections store normalized embeddings", "[flat]") {
    Collection col;
    col.insert({"a", {3.0F, 4.0F}, {}});

    const auto doc = col.find("a");
    REQUIRE(doc.has_value());
    CHECK(doc->embedding[0] == Approx(0.6F));
    CHECK(doc->embedding[1] == Approx(0.8F));

    // Scale-invariant query; score of a vector with itself is 1.
    const auto results = col.search({30.0F, 40.0F}, 1);
    REQUIRE(results.size() == 1);
    CHECK(results[0].score == Approx(1.0F).margin(1e-5));
}

TEST_CASE("euclidean and dot product collections keep raw embeddings", "[flat]") {
    for (auto type : {MetricType::Euclidean, MetricType::DotProduct}) {
        Collection col(makeMetric(type));
        col.insert({"a", {3.0F, 4.0F}, {}});
        const auto doc = col.find("a");
        REQUIRE(doc.has_value());
        CHECK(doc->embedding[0] == Approx(3.0F));
        CHECK(doc->embedding[1] == Approx(4.0F));
    }
}

TEST_CASE("top-k matches a naive reference", "[flat]") {
    constexpr std::size_t n = 200;
    constexpr std::size_t dim = 16;
    for (auto type : kMetrics) {
        std::mt19937 rng(1234);
        const auto docs = makeDocs(rng, n, dim);
        Collection col(makeMetric(type));
        col.insertBatch(docs);

        for (std::size_t k : {std::size_t{1}, std::size_t{5}, n, n + 3}) {
            for (int trial = 0; trial < 3; ++trial) {
                const auto q = randomVector(rng, dim);
                checkAgainstReference(col.search(q, k), reference(type, docs, q, k));
            }
        }
    }
}

TEST_CASE("search edge cases", "[flat]") {
    Collection col;
    col.insert({"a", {1.0F, 0.0F}, {}});
    CHECK(col.search({1.0F, 0.0F}, 0).empty());
    CHECK(col.search({1.0F, 0.0F}, 10).size() == 1);
    CHECK_THROWS_AS(col.search({1.0F, 0.0F, 0.0F}, 1), std::invalid_argument);
}

TEST_CASE("remove then search", "[flat]") {
    constexpr std::size_t n = 120;
    constexpr std::size_t dim = 8;
    for (auto type : kMetrics) {
        std::mt19937 rng(99);
        auto docs = makeDocs(rng, n, dim);
        Collection col(makeMetric(type));
        col.insertBatch(docs);

        // First, last, middle and a few more; exercises swap-remove paths.
        for (const char* id : {"id-0", "id-119", "id-60", "id-1", "id-118", "id-77"}) {
            REQUIRE(col.remove(id));
            docs.erase(std::remove_if(docs.begin(), docs.end(),
                                      [id](const Document& d) { return d.id == id; }),
                       docs.end());
        }
        REQUIRE(col.size() == docs.size());
        CHECK_FALSE(col.find("id-60").has_value());

        for (const auto& d : docs) {  // map and metadata stay consistent
            const auto found = col.find(d.id);
            REQUIRE(found.has_value());
            CHECK(found->metadata == d.metadata);
        }

        const auto q = randomVector(rng, dim);
        checkAgainstReference(col.search(q, 10), reference(type, docs, q, 10));
    }
}

TEST_CASE("update then search", "[flat]") {
    constexpr std::size_t n = 100;
    constexpr std::size_t dim = 8;
    for (auto type : kMetrics) {
        std::mt19937 rng(7);
        auto docs = makeDocs(rng, n, dim);
        Collection col(makeMetric(type));
        col.insertBatch(docs);

        for (std::size_t i : {std::size_t{0}, std::size_t{50}, std::size_t{99}}) {
            docs[i].embedding = randomVector(rng, dim);
            docs[i].metadata = {{"group", "updated"}, {"parity", "even"}};
            col.update(docs[i]);
        }
        CHECK(col.size() == n);
        CHECK_THROWS_AS(col.update({"missing", randomVector(rng, dim), {}}), std::invalid_argument);

        const auto q = randomVector(rng, dim);
        checkAgainstReference(col.search(q, 10), reference(type, docs, q, 10));
        checkAgainstReference(col.search(q, 10, {{"group", "updated"}}),
                              reference(type, docs, q, 10, {{"group", "updated"}}));
    }
}

TEST_CASE("filter combined with top-k", "[flat]") {
    constexpr std::size_t n = 150;
    constexpr std::size_t dim = 8;
    for (auto type : kMetrics) {
        std::mt19937 rng(21);
        const auto docs = makeDocs(rng, n, dim);
        Collection col(makeMetric(type));
        col.insertBatch(docs);

        const auto q = randomVector(rng, dim);
        const lattice::Metadata one = {{"group", "1"}};
        const lattice::Metadata two = {{"group", "1"}, {"parity", "even"}};
        for (std::size_t k : {std::size_t{1}, std::size_t{5}, n}) {
            checkAgainstReference(col.search(q, k, one), reference(type, docs, q, k, one));
            checkAgainstReference(col.search(q, k, two), reference(type, docs, q, k, two));
        }
        CHECK(col.search(q, 5, {{"group", "nope"}}).empty());
    }
}

TEST_CASE("zero vectors are rejected for cosine", "[flat]") {
    Collection col;
    CHECK_THROWS_AS(col.insert({"z", {0.0F, 0.0F}, {}}), std::invalid_argument);
    CHECK(col.size() == 0);
    CHECK_FALSE(col.dimension().has_value());

    col.insert({"a", {1.0F, 0.0F}, {}});
    CHECK_THROWS_AS(col.insert({"z", {0.0F, 0.0F}, {}}), std::invalid_argument);
    CHECK_THROWS_AS(col.update({"a", {0.0F, 0.0F}, {}}), std::invalid_argument);
    CHECK_THROWS_AS(col.search({0.0F, 0.0F}, 1), std::invalid_argument);

    // The failed update left the stored vector alone.
    const auto a = col.find("a");
    REQUIRE(a.has_value());
    CHECK(a->embedding[0] == Approx(1.0F));
    CHECK(col.size() == 1);

    // Other metrics accept zero vectors.
    Collection euclid(makeMetric(MetricType::Euclidean));
    CHECK_NOTHROW(euclid.insert({"z", {0.0F, 0.0F}, {}}));
}
