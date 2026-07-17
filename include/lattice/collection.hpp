#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <lattice/document.hpp>
#include <lattice/search/flat_search.hpp>

namespace lattice {

class Collection {
public:
    Collection() = default;

    void insert(Document document);
    void update(Document document);
    bool remove(const std::string& id);

    const Document* find(const std::string& id) const;
    std::vector<SearchResult> search(const std::vector<float>& query,
                                     std::size_t top_k) const;

    std::size_t size() const noexcept;
    std::optional<std::size_t> dimension() const noexcept;

private:
    std::vector<Document> documents_;
    FlatSearch search_engine_;
    std::optional<std::size_t> dimension_;

    void validateDocument(const Document& document) const;
    void validateQuery(const std::vector<float>& query) const;
    void recomputeDimension();
};

}  // namespace lattice
