#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <lattice/collection.hpp>
#include <lattice/distance/cosine_similarity.hpp>

TEST_CASE("cosine similarity of identical vectors is one", "[basic]") {
    lattice::CosineSimilarity similarity;
    const float score = similarity.compute({1.0F, 0.0F}, {1.0F, 0.0F});
    CHECK(score == Catch::Approx(1.0F).margin(1e-5));
}

TEST_CASE("collection search ranks by similarity", "[basic]") {
    lattice::Collection collection;

    collection.insert({"doc-a", {1.0F, 0.0F}, {{"topic", "alpha"}}});
    collection.insert({"doc-b", {0.0F, 1.0F}, {{"topic", "beta"}}});
    collection.insert({"doc-c", {0.7F, 0.3F}, {{"topic", "gamma"}}});

    const auto results = collection.search({1.0F, 0.0F}, 2);

    REQUIRE(results.size() == 2);
    CHECK(results[0].id == "doc-a");
    CHECK(results[1].id == "doc-c");
    CHECK(results[0].metadata.at("topic") == "alpha");
}

TEST_CASE("collection rejects dimension mismatch", "[basic]") {
    lattice::Collection collection;
    collection.insert({"doc-a", {1.0F, 0.0F}, {}});

    CHECK_THROWS_AS(collection.insert({"doc-b", {1.0F, 0.0F, 0.5F}, {}}),
                    std::invalid_argument);
}

TEST_CASE("collection remove", "[basic]") {
    lattice::Collection collection;
    collection.insert({"doc-a", {1.0F, 0.0F}, {}});
    collection.insert({"doc-b", {0.0F, 1.0F}, {}});

    CHECK(collection.remove("doc-a"));
    CHECK(collection.find("doc-a") == nullptr);
    CHECK(collection.size() == 1);
    CHECK_FALSE(collection.remove("missing"));
}
