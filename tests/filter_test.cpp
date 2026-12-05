#include <memory>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <lattice/collection.hpp>
#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>

TEST_CASE("metadata filtering", "[filter]") {
    lattice::Collection col;

    col.insert({"doc-1", {1.0F, 0.0F}, {{"category", "news"}, {"author", "alice"}}});
    col.insert({"doc-2", {0.9F, 0.1F}, {{"category", "tech"}, {"author", "bob"}}});
    col.insert({"doc-3", {0.8F, 0.2F}, {{"category", "news"}, {"author", "carol"}}});
    col.insert({"doc-4", {0.7F, 0.3F}, {{"category", "tech"}, {"author", "alice"}}});

    SECTION("single filter") {
        auto results = col.search({1.0F, 0.0F}, 5, {{"category", "news"}});
        REQUIRE(results.size() == 2);
        CHECK(results[0].id == "doc-1");
        CHECK(results[1].id == "doc-3");
    }
    SECTION("multiple filters are ANDed") {
        auto results =
            col.search({1.0F, 0.0F}, 5, {{"category", "news"}, {"author", "alice"}});
        REQUIRE(results.size() == 1);
        CHECK(results[0].id == "doc-1");
    }
    SECTION("non-matching filter") {
        auto results = col.search({1.0F, 0.0F}, 5, {{"category", "sports"}});
        CHECK(results.empty());
    }
    SECTION("empty filter returns all, sorted") {
        auto results = col.search({1.0F, 0.0F}, 2, {});
        REQUIRE(results.size() == 2);
        CHECK(results[0].id == "doc-1");
        CHECK(results[1].id == "doc-2");
    }
}

TEST_CASE("euclidean collection ranks nearest first", "[filter]") {
    auto euclidean = std::make_shared<lattice::EuclideanDistance>();
    lattice::Collection col(euclidean);

    col.insert({"point-origin", {0.0F, 0.0F}, {}});
    col.insert({"point-near", {1.0F, 1.0F}, {}});
    col.insert({"point-far", {10.0F, 10.0F}, {}});

    auto results = col.search({0.0F, 0.0F}, 3);
    REQUIRE(results.size() == 3);
    CHECK(results[0].id == "point-origin");
    CHECK(results[0].score == Catch::Approx(0.0F).margin(1e-5));
    CHECK(results[1].id == "point-near");
    CHECK(results[2].id == "point-far");
}

TEST_CASE("batch insert", "[filter]") {
    lattice::Collection col;
    std::vector<lattice::Document> batch = {
        {"b-1", {1.0F, 0.0F}, {{"k", "1"}}},
        {"b-2", {0.0F, 1.0F}, {{"k", "2"}}},
        {"b-3", {0.5F, 0.5F}, {{"k", "3"}}}};

    col.insertBatch(std::move(batch));
    CHECK(col.size() == 3);
    CHECK(col.find("b-2").has_value());
}
