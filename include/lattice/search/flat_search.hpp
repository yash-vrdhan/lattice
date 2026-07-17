#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <lattice/document.hpp>
#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/metadata.hpp>

namespace lattice {

struct SearchResult {
    std::string id;
    float score;
    Metadata metadata;
};

class FlatSearch {
public:
    explicit FlatSearch(CosineSimilarity similarity = {});

    std::vector<SearchResult> search(const std::vector<Document>& documents,
                                     const std::vector<float>& query,
                                     std::size_t top_k) const;

private:
    CosineSimilarity similarity_;
};

}  // namespace lattice
