#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

#include <lattice/collection.hpp>
#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>

namespace {

bool almostEqual(float lhs, float rhs, float epsilon = 1e-5F) {
    return std::fabs(lhs - rhs) < epsilon;
}

void testMetadataFiltering() {
    lattice::Collection col;

    col.insert({"doc-1", {1.0F, 0.0F}, {{"category", "news"}, {"author", "alice"}}});
    col.insert({"doc-2", {0.9F, 0.1F}, {{"category", "tech"}, {"author", "bob"}}});
    col.insert({"doc-3", {0.8F, 0.2F}, {{"category", "news"}, {"author", "carol"}}});
    col.insert({"doc-4", {0.7F, 0.3F}, {{"category", "tech"}, {"author", "alice"}}});

    // Query with filter: category == news
    auto results_news = col.search({1.0F, 0.0F}, 5, {{"category", "news"}});
    assert(results_news.size() == 2);
    assert(results_news[0].id == "doc-1");
    assert(results_news[1].id == "doc-3");

    // Query with multiple filters: category == news AND author == alice
    auto results_alice_news = col.search({1.0F, 0.0F}, 5, {{"category", "news"}, {"author", "alice"}});
    assert(results_alice_news.size() == 1);
    assert(results_alice_news[0].id == "doc-1");

    // Query with non-matching filter
    auto results_empty = col.search({1.0F, 0.0F}, 5, {{"category", "sports"}});
    assert(results_empty.empty());

    // Query with empty filter (returns all sorted)
    auto results_all = col.search({1.0F, 0.0F}, 2, {});
    assert(results_all.size() == 2);
    assert(results_all[0].id == "doc-1");
    assert(results_all[1].id == "doc-2");
}

void testEuclideanCollectionSearch() {
    auto euclidean = std::make_shared<lattice::EuclideanDistance>();
    lattice::Collection col(euclidean);

    col.insert({"point-origin", {0.0F, 0.0F}, {}});
    col.insert({"point-near", {1.0F, 1.0F}, {}});
    col.insert({"point-far", {10.0F, 10.0F}, {}});

    // Euclidean search: closest point (lowest score/distance) should be ranked first!
    auto results = col.search({0.0F, 0.0F}, 3);
    assert(results.size() == 3);
    assert(results[0].id == "point-origin");
    assert(almostEqual(results[0].score, 0.0F));
    assert(results[1].id == "point-near");
    assert(results[2].id == "point-far");
}

void testBatchInsert() {
    lattice::Collection col;
    std::vector<lattice::Document> batch = {
        {"b-1", {1.0F, 0.0F}, {{"k", "1"}}},
        {"b-2", {0.0F, 1.0F}, {{"k", "2"}}},
        {"b-3", {0.5F, 0.5F}, {{"k", "3"}}}
    };

    col.insertBatch(std::move(batch));
    assert(col.size() == 3);
    assert(col.find("b-2") != nullptr);
}

}  // namespace

int main() {
    testMetadataFiltering();
    testEuclideanCollectionSearch();
    testBatchInsert();
    std::cout << "All filter and search tests passed!" << std::endl;
    return 0;
}
