#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/distance_metric.hpp>
#include <lattice/document.hpp>
#include <lattice/metadata.hpp>

namespace lattice {

struct SearchResult {
    std::string id;
    float score;
    Metadata metadata;
};

class FlatSearch {
public:
    explicit FlatSearch(std::shared_ptr<DistanceMetric> metric = std::make_shared<CosineSimilarity>());
    explicit FlatSearch(CosineSimilarity similarity);

    std::vector<SearchResult> search(const std::vector<Document>& documents,
                                     const std::vector<float>& query,
                                     std::size_t top_k,
                                     const Metadata& filter = {}) const;

    const DistanceMetric& metric() const noexcept { return *metric_; }

private:
    std::shared_ptr<DistanceMetric> metric_;
};

}  // namespace lattice
