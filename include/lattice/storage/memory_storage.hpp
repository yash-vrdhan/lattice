#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include <lattice/storage/storage_engine.hpp>

namespace lattice {

class MemoryStorage : public StorageEngine {
public:
    void save(const std::string& path,
              const std::vector<Document>& documents) const override;

    std::vector<Document> load(const std::string& path) const override;

    void clear();

private:
    mutable std::unordered_map<std::string, std::vector<Document>> storage_;
};

}  // namespace lattice
