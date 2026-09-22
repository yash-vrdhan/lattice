#include <lattice/storage/memory_storage.hpp>

#include <stdexcept>

namespace lattice {

void MemoryStorage::save(const std::string& path,
                         const std::vector<Document>& documents) const {
    storage_[path] = documents;
}

std::vector<Document> MemoryStorage::load(const std::string& path) const {
    auto it = storage_.find(path);
    if (it == storage_.end()) {
        throw std::runtime_error("path not found in memory storage: " + path);
    }
    return it->second;
}

void MemoryStorage::clear() {
    storage_.clear();
}

}  // namespace lattice
