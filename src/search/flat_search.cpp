#include <lattice/search/flat_search.hpp>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace lattice {

namespace {

bool matchesFilter(const Metadata& doc_meta, const Metadata& filter) {
    if (filter.empty()) {
        return true;
    }
    for (const auto& [key, value] : filter) {
        auto it = doc_meta.find(key);
        if (it == doc_meta.end() || it->second != value) {
            return false;
        }
    }
    return true;
}

}  // namespace

FlatSearch::FlatSearch(std::shared_ptr<DistanceMetric> metric)
    : metric_(std::move(metric)) {
    if (!metric_) {
        throw std::invalid_argument("distance metric cannot be null");
    }
}

FlatSearch::FlatSearch(CosineSimilarity similarity)
    : metric_(std::make_shared<CosineSimilarity>(std::move(similarity))) {}

std::vector<SearchResult> FlatSearch::search(
    const std::vector<Document>& documents,
    const std::vector<float>& query,
    std::size_t top_k,
    const Metadata& filter) const {
    std::vector<SearchResult> results;

    if (documents.empty() || top_k == 0) {
        return results;
    }

    results.reserve(documents.size());

    for (const auto& document : documents) {
        if (!matchesFilter(document.metadata, filter)) {
            continue;
        }

        results.push_back(SearchResult{
            document.id,
            metric_->compute(document.embedding, query),
            document.metadata,
        });
    }

    if (results.empty()) {
        return results;
    }

    const auto result_count = std::min(top_k, results.size());
    const bool is_similarity = metric_->isSimilarity();

    std::partial_sort(
        results.begin(),
        results.begin() + static_cast<std::ptrdiff_t>(result_count),
        results.end(),
        [is_similarity](const SearchResult& lhs, const SearchResult& rhs) {
            if (is_similarity) {
                return lhs.score > rhs.score;
            }
            return lhs.score < rhs.score;
        });
    results.resize(result_count);

    return results;
}

}  // namespace lattice
