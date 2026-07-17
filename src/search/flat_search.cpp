#include <lattice/search/flat_search.hpp>

#include <algorithm>
#include <utility>

namespace lattice {

FlatSearch::FlatSearch(CosineSimilarity similarity)
    : similarity_(std::move(similarity)) {}

std::vector<SearchResult> FlatSearch::search(
    const std::vector<Document>& documents,
    const std::vector<float>& query,
    std::size_t top_k) const {
    std::vector<SearchResult> results;

    if (documents.empty() || top_k == 0) {
        return results;
    }

    results.reserve(documents.size());

    for (const auto& document : documents) {
        results.push_back(SearchResult{
            document.id,
            similarity_.compute(document.embedding, query),
            document.metadata,
        });
    }

    const auto result_count = std::min(top_k, results.size());
    std::partial_sort(
        results.begin(),
        results.begin() + static_cast<std::ptrdiff_t>(result_count),
        results.end(),
        [](const SearchResult& lhs, const SearchResult& rhs) {
            return lhs.score > rhs.score;
        });
    results.resize(result_count);

    return results;
}

}  // namespace lattice
