#pragma once

#include <string>
#include <vector>

#include <lattice/storage/storage_engine.hpp>

namespace lattice {

class BinaryStorage : public StorageEngine {
public:
    void save(const std::string& path,
              const std::vector<Document>& documents) const override;

    std::vector<Document> load(const std::string& path) const override;
};

}  // namespace lattice
