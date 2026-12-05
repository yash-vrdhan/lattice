#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <lattice/storage/storage_engine.hpp>

namespace lattice {

class BinaryStorage : public StorageEngine {
public:
    void save(const std::string& path,
              const std::vector<Document>& documents) const override;

    std::vector<Document> load(const std::string& path) const override;

    std::vector<uint8_t> serialize(const std::vector<Document>& documents) const;
    std::vector<Document> deserialize(const uint8_t* data, std::size_t size) const;
    std::vector<Document> deserialize(const std::vector<uint8_t>& bytes) const;
};

}  // namespace lattice
