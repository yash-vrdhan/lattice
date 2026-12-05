#include <stdexcept>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>

using Catch::Approx;

TEST_CASE("cosine similarity", "[distance]") {
    lattice::CosineSimilarity cosine;
    CHECK(cosine.type() == lattice::MetricType::Cosine);
    CHECK(cosine.isSimilarity());

    SECTION("parallel unit vectors") {
        CHECK(cosine.compute({1.0F, 0.0F}, {1.0F, 0.0F}) == Approx(1.0F).margin(1e-5));
    }
    SECTION("orthogonal vectors") {
        CHECK(cosine.compute({1.0F, 0.0F}, {0.0F, 1.0F}) == Approx(0.0F).margin(1e-5));
    }
    SECTION("opposite vectors") {
        CHECK(cosine.compute({1.0F, 0.0F}, {-1.0F, 0.0F}) == Approx(-1.0F).margin(1e-5));
    }
    SECTION("dimension mismatch throws") {
        CHECK_THROWS_AS(cosine.compute({1.0F, 0.0F}, {1.0F, 0.0F, 0.5F}),
                        std::invalid_argument);
    }
    SECTION("empty vectors throw") {
        CHECK_THROWS_AS(cosine.compute({}, {}), std::invalid_argument);
    }
}

TEST_CASE("euclidean distance", "[distance]") {
    lattice::EuclideanDistance euclidean;
    CHECK(euclidean.type() == lattice::MetricType::Euclidean);
    CHECK_FALSE(euclidean.isSimilarity());

    SECTION("same point is distance zero") {
        CHECK(euclidean.compute({1.0F, 2.0F, 3.0F}, {1.0F, 2.0F, 3.0F}) ==
              Approx(0.0F).margin(1e-5));
    }
    SECTION("3-4-5 right triangle") {
        CHECK(euclidean.compute({0.0F, 0.0F}, {3.0F, 4.0F}) == Approx(5.0F).margin(1e-5));
    }
    SECTION("dimension mismatch throws") {
        CHECK_THROWS_AS(euclidean.compute({1.0F}, {1.0F, 2.0F}), std::invalid_argument);
    }
}

TEST_CASE("dot product", "[distance]") {
    lattice::DotProductDistance dot;
    CHECK(dot.type() == lattice::MetricType::DotProduct);
    CHECK(dot.isSimilarity());

    SECTION("1*4 + 2*5 + 3*6 = 32") {
        CHECK(dot.compute({1.0F, 2.0F, 3.0F}, {4.0F, 5.0F, 6.0F}) ==
              Approx(32.0F).margin(1e-5));
    }
    SECTION("dimension mismatch throws") {
        CHECK_THROWS_AS(dot.compute({1.0F}, {1.0F, 2.0F}), std::invalid_argument);
    }
}
