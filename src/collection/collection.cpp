#include <lattice/collection.hpp>

#include <stdexcept>

namespace lattice {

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
                                             std::size_t top_k) const {
    validateQuery(query);
    return search_engine_.search(documents_, query, top_k);
}

std::size_t Collection::size() const noexcept { return documents_.size(); }

std::optional<std::size_t> Collection::dimension() const noexcept {
    return dimension_;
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
