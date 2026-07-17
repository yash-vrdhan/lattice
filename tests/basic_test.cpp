#include <cassert>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include <lattice/collection.hpp>
#include <lattice/distance/cosine_similarity.hpp>

namespace {

bool almostEqual(float lhs, float rhs, float epsilon = 1e-5F) {
    return std::fabs(lhs - rhs) < epsilon;
}

void testCosineSimilarity() {
    lattice::CosineSimilarity similarity;
    const float score = similarity.compute({1.0F, 0.0F}, {1.0F, 0.0F});
    assert(almostEqual(score, 1.0F));
}

void testCollectionSearchRanksBySimilarity() {
    lattice::Collection collection;

    collection.insert({"doc-a", {1.0F, 0.0F}, {{"topic", "alpha"}}});
    collection.insert({"doc-b", {0.0F, 1.0F}, {{"topic", "beta"}}});
    collection.insert({"doc-c", {0.7F, 0.3F}, {{"topic", "gamma"}}});

    const auto results = collection.search({1.0F, 0.0F}, 2);

    assert(results.size() == 2);
    assert(results[0].id == "doc-a");
    assert(results[1].id == "doc-c");
    assert(results[0].metadata.at("topic") == "alpha");
}

void testCollectionRejectsDimensionMismatch() {
    lattice::Collection collection;
    collection.insert({"doc-a", {1.0F, 0.0F}, {}});

    bool threw = false;

    try {
        collection.insert({"doc-b", {1.0F, 0.0F, 0.5F}, {}});
    } catch (const std::invalid_argument&) {
        threw = true;
    }

    assert(threw);
}

void testCollectionRemove() {
    lattice::Collection collection;
    collection.insert({"doc-a", {1.0F, 0.0F}, {}});
    collection.insert({"doc-b", {0.0F, 1.0F}, {}});

    assert(collection.remove("doc-a"));
    assert(collection.find("doc-a") == nullptr);
    assert(collection.size() == 1);
    assert(!collection.remove("missing"));
}

}  // namespace

int main() {
    testCosineSimilarity();
    testCollectionSearchRanksBySimilarity();
    testCollectionRejectsDimensionMismatch();
    testCollectionRemove();
    return 0;
}
