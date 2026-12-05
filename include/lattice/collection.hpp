#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/distance_metric.hpp>
#include <lattice/document.hpp>
#include <lattice/search/flat_search.hpp>

namespace lattice {

class StorageEngine;
class BinaryStorage;

class Collection {
public:
    Collection();
    explicit Collection(std::shared_ptr<DistanceMetric> metric);

    void insert(Document document);
    void insertBatch(std::vector<Document> documents);
    void update(Document document);
    bool remove(const std::string& id);

    const Document* find(const std::string& id) const;
    const std::vector<Document>& documents() const noexcept { return documents_; }

    std::vector<SearchResult> search(const std::vector<float>& query,
                                     std::size_t top_k,
                                     const Metadata& filter = {}) const;

    void save(const StorageEngine& engine, const std::string& path) const;
    void load(const StorageEngine& engine, const std::string& path);

    std::vector<uint8_t> serialize(const BinaryStorage& storage) const;
    void deserialize(const BinaryStorage& storage, const uint8_t* data, std::size_t size);
    void deserialize(const BinaryStorage& storage, const std::vector<uint8_t>& bytes);

    std::size_t size() const noexcept;
    std::optional<std::size_t> dimension() const noexcept;
    const DistanceMetric& metric() const noexcept;

private:
    std::vector<Document> documents_;
    FlatSearch search_engine_;
    std::optional<std::size_t> dimension_;

    void validateDocument(const Document& document) const;
    void validateQuery(const std::vector<float>& query) const;
    void recomputeDimension();
};

}  // namespace lattice
