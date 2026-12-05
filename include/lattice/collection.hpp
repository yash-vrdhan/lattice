#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/distance_metric.hpp>
#include <lattice/document.hpp>
#include <lattice/search/flat_search.hpp>
#include <lattice/search/search_engine.hpp>
#include <lattice/search/search_result.hpp>

namespace lattice {

class StorageEngine;
class BinaryStorage;

enum class IndexType { Flat, Hnsw };

struct HnswParams {
    std::size_t M = 16;  // M0 = 2*M
    std::size_t ef_construction = 200;
    std::size_t ef_search = 50;
    std::uint64_t seed = 42;
    bool heuristic = true;
};

struct IndexConfig {
    IndexType type = IndexType::Flat;
    HnswParams hnsw{};
};

class Collection {
public:
    Collection();
    explicit Collection(std::shared_ptr<DistanceMetric> metric, IndexConfig config = {});

    void insert(Document document);
    void insertBatch(std::vector<Document> documents);
    void update(Document document);
    bool remove(const std::string& id);

    // Materialized copy of the stored document (the engine owns the vector).
    std::optional<Document> find(const std::string& id) const;
    // Materialized copies of all documents, in slot order.
    std::vector<Document> documents() const;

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

    void setEfSearch(std::size_t ef);  // no-op for Flat
    const IndexConfig& indexConfig() const noexcept { return config_; }

private:
    std::shared_ptr<DistanceMetric> metric_;
    IndexConfig config_;
    std::unique_ptr<SearchEngine> engine_;
    std::vector<std::string> ids_;      // by slot
    std::vector<Metadata> metadata_;    // by slot
    std::unordered_map<std::string, std::size_t> slot_of_;
    std::optional<std::size_t> dimension_;

    void validateDocument(const Document& document) const;
    void validateQuery(const std::vector<float>& query) const;
    void addDocument(Document&& document);
    void adopt(std::vector<Document> docs, const char* what);
};

}  // namespace lattice
