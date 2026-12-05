#include <cassert>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>

namespace {

bool almostEqual(float lhs, float rhs, float epsilon = 1e-5F) {
    return std::fabs(lhs - rhs) < epsilon;
}

void testCosineSimilarity() {
    lattice::CosineSimilarity cosine;
    assert(cosine.type() == lattice::MetricType::Cosine);
    assert(cosine.isSimilarity());

    // Parallel unit vectors
    float score1 = cosine.compute({1.0F, 0.0F}, {1.0F, 0.0F});
    assert(almostEqual(score1, 1.0F));

    // Orthogonal vectors
    float score2 = cosine.compute({1.0F, 0.0F}, {0.0F, 1.0F});
    assert(almostEqual(score2, 0.0F));

    // Opposite vectors
    float score3 = cosine.compute({1.0F, 0.0F}, {-1.0F, 0.0F});
    assert(almostEqual(score3, -1.0F));

    // Dimension mismatch
    bool threw = false;
    try {
        cosine.compute({1.0F, 0.0F}, {1.0F, 0.0F, 0.5F});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);

    // Empty vector
    threw = false;
    try {
        cosine.compute({}, {});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

void testEuclideanDistance() {
    lattice::EuclideanDistance euclidean;
    assert(euclidean.type() == lattice::MetricType::Euclidean);
    assert(!euclidean.isSimilarity());

    // Same point -> distance 0
    float d1 = euclidean.compute({1.0F, 2.0F, 3.0F}, {1.0F, 2.0F, 3.0F});
    assert(almostEqual(d1, 0.0F));

    // 3-4-5 right triangle
    float d2 = euclidean.compute({0.0F, 0.0F}, {3.0F, 4.0F});
    assert(almostEqual(d2, 5.0F));

    // Dimension mismatch
    bool threw = false;
    try {
        euclidean.compute({1.0F}, {1.0F, 2.0F});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

void testDotProductDistance() {
    lattice::DotProductDistance dot;
    assert(dot.type() == lattice::MetricType::DotProduct);
    assert(dot.isSimilarity());

    float p1 = dot.compute({1.0F, 2.0F, 3.0F}, {4.0F, 5.0F, 6.0F});
    // 1*4 + 2*5 + 3*6 = 4 + 10 + 18 = 32
    assert(almostEqual(p1, 32.0F));

    // Dimension mismatch
    bool threw = false;
    try {
        dot.compute({1.0F}, {1.0F, 2.0F});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

}  // namespace

int main() {
    testCosineSimilarity();
    testEuclideanDistance();
    testDotProductDistance();
    std::cout << "All distance metric tests passed!" << std::endl;
    return 0;
}
