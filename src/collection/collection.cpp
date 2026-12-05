#include <lattice/collection.hpp>

#include <stdexcept>
#include <unordered_set>
#include <utility>

#include <lattice/storage/binary_storage.hpp>
#include <lattice/storage/storage_engine.hpp>

namespace lattice {

Collection::Collection()
    : search_engine_(std::make_shared<CosineSimilarity>()) {}

Collection::Collection(std::shared_ptr<DistanceMetric> metric)
    : search_engine_(std::move(metric)) {}

void Collection::insert(Document document) {
    validateDocument(document);

    if (find(document.id) != nullptr) {
        throw std::invalid_argument("document id already exists");
    }

    if (!dimension_.has_value()) {
        dimension_ = document.embedding.size();
    }

    documents_.push_back(std::move(document));
}

void Collection::insertBatch(std::vector<Document> documents) {
    for (auto& document : documents) {
        validateDocument(document);

        if (find(document.id) != nullptr) {
            throw std::invalid_argument("document id already exists: " + document.id);
        }

        if (!dimension_.has_value()) {
            dimension_ = document.embedding.size();
        }

        documents_.push_back(std::move(document));
    }
}

void Collection::update(Document document) {
    validateDocument(document);

    for (auto& existing : documents_) {
        if (existing.id == document.id) {
            existing = std::move(document);
            return;
        }
    }

    throw std::invalid_argument("document id does not exist");
}

bool Collection::remove(const std::string& id) {
    for (auto it = documents_.begin(); it != documents_.end(); ++it) {
        if (it->id == id) {
            documents_.erase(it);
            recomputeDimension();
            return true;
        }
    }

    return false;
}

const Document* Collection::find(const std::string& id) const {
    for (const auto& document : documents_) {
        if (document.id == id) {
            return &document;
        }
    }

    return nullptr;
}

std::vector<SearchResult> Collection::search(const std::vector<float>& query,
                                             std::size_t top_k,
                                             const Metadata& filter) const {
    validateQuery(query);
    return search_engine_.search(documents_, query, top_k, filter);
}

void Collection::save(const StorageEngine& engine, const std::string& path) const {
    engine.save(path, documents_);
}

void Collection::load(const StorageEngine& engine, const std::string& path) {
    auto docs = engine.load(path);

    std::optional<std::size_t> expected_dim;
    std::unordered_set<std::string> seen_ids;
    seen_ids.reserve(docs.size());

    for (const auto& doc : docs) {
        if (doc.id.empty()) {
            throw std::invalid_argument("loaded document id cannot be empty");
        }
        if (!seen_ids.insert(doc.id).second) {
            throw std::invalid_argument("loaded document has duplicate id: " + doc.id);
        }
        if (doc.embedding.empty()) {
            throw std::invalid_argument("loaded document embedding cannot be empty");
        }
        if (!expected_dim.has_value()) {
            expected_dim = doc.embedding.size();
        } else if (doc.embedding.size() != *expected_dim) {
            throw std::invalid_argument("loaded document embedding dimension mismatch");
        }
    }

    documents_ = std::move(docs);
    recomputeDimension();
}

std::vector<uint8_t> Collection::serialize(const BinaryStorage& storage) const {
    return storage.serialize(documents_);
}

void Collection::deserialize(const BinaryStorage& storage, const uint8_t* data, std::size_t size) {
    auto docs = storage.deserialize(data, size);

    std::optional<std::size_t> expected_dim;
    std::unordered_set<std::string> seen_ids;
    seen_ids.reserve(docs.size());

    for (const auto& doc : docs) {
        if (doc.id.empty()) {
            throw std::invalid_argument("deserialized document id cannot be empty");
        }
        if (!seen_ids.insert(doc.id).second) {
            throw std::invalid_argument("deserialized document has duplicate id: " + doc.id);
        }
        if (doc.embedding.empty()) {
            throw std::invalid_argument("deserialized document embedding cannot be empty");
        }
        if (!expected_dim.has_value()) {
            expected_dim = doc.embedding.size();
        } else if (doc.embedding.size() != *expected_dim) {
            throw std::invalid_argument("deserialized document embedding dimension mismatch");
        }
    }

    documents_ = std::move(docs);
    recomputeDimension();
}

void Collection::deserialize(const BinaryStorage& storage, const std::vector<uint8_t>& bytes) {
    deserialize(storage, bytes.data(), bytes.size());
}

std::size_t Collection::size() const noexcept { return documents_.size(); }

std::optional<std::size_t> Collection::dimension() const noexcept {
    return dimension_;
}

const DistanceMetric& Collection::metric() const noexcept {
    return search_engine_.metric();
}

void Collection::validateDocument(const Document& document) const {
    if (document.id.empty()) {
        throw std::invalid_argument("document id cannot be empty");
    }

    if (document.embedding.empty()) {
        throw std::invalid_argument("document embedding cannot be empty");
    }

    if (dimension_.has_value() && document.embedding.size() != *dimension_) {
        throw std::invalid_argument("document embedding dimension mismatch");
    }
}

void Collection::validateQuery(const std::vector<float>& query) const {
    if (query.empty()) {
        throw std::invalid_argument("query embedding cannot be empty");
    }

    if (!dimension_.has_value()) {
        throw std::invalid_argument("cannot search an empty collection");
    }

    if (query.size() != *dimension_) {
        throw std::invalid_argument("query embedding dimension mismatch");
    }
}

void Collection::recomputeDimension() {
    if (documents_.empty()) {
        dimension_.reset();
        return;
    }

    dimension_ = documents_.front().embedding.size();
}

}  // namespace lattice
