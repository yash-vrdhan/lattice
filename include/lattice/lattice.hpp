#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <lattice/collection.hpp>
#include <lattice/distance/cosine_similarity.hpp>
#include <lattice/distance/distance_metric.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>
#include <lattice/document.hpp>
#include <lattice/metadata.hpp>
#include <lattice/search/flat_search.hpp>
#include <lattice/storage/binary_storage.hpp>
#include <lattice/storage/memory_storage.hpp>
#include <lattice/storage/storage_engine.hpp>

namespace lattice {

class Lattice {
public:
    Lattice() = default;

    Collection& createCollection(const std::string& name,
                                 std::shared_ptr<DistanceMetric> metric = std::make_shared<CosineSimilarity>(),
                                 IndexConfig config = {});

    Collection& getCollection(const std::string& name);
    const Collection& getCollection(const std::string& name) const;

    bool hasCollection(const std::string& name) const;
    bool dropCollection(const std::string& name);
    std::vector<std::string> listCollections() const;
    std::size_t collectionCount() const noexcept;

    // Database-wide serialization (snapshots)
    std::vector<uint8_t> exportDatabase() const;
    void importDatabase(const uint8_t* data, std::size_t size);
    void importDatabase(const std::vector<uint8_t>& bytes);

    void save(const std::string& path) const;
    void load(const std::string& path);

private:
    std::unordered_map<std::string, Collection> collections_;
};

}  // namespace lattice
