#pragma once

#include <string>
#include <vector>

#include <lattice/document.hpp>

namespace lattice {

class StorageEngine {
public:
    virtual ~StorageEngine() = default;

    virtual void save(const std::string& path,
                      const std::vector<Document>& documents) const = 0;

    virtual std::vector<Document> load(const std::string& path) const = 0;
};

}  // namespace lattice
