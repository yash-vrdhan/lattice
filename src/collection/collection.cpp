#include <lattice/collection.hpp>

#include <cmath>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#include <lattice/distance/kernels.hpp>
#include <lattice/storage/binary_storage.hpp>
#include <lattice/storage/storage_engine.hpp>

namespace lattice {

namespace {

// The single place engines are constructed from an IndexConfig.
std::unique_ptr<SearchEngine> makeEngine(const IndexConfig& config, MetricType metric) {
    switch (config.type) {
        case IndexType::Flat:
            return std::make_unique<FlatSearch>(metric);
        case IndexType::Hnsw:
            return std::make_unique<HnswSearch>(metric, config.hnsw);
    }
    throw std::invalid_argument("unknown index type");
}

// Cosine collections store unit vectors so the engine can score with a dot
// product. A zero vector has no direction and is rejected.
void normalizeForCosine(MetricType metric, float* vec, std::size_t dim, const char* what) {
    if (metric == MetricType::Cosine && kernels::normalize(vec, dim) == 0.0F) {
        throw std::invalid_argument(std::string(what) + " must be a non-zero vector for cosine similarity");
    }
}

}  // namespace

Collection::Collection() : Collection(std::make_shared<CosineSimilarity>()) {}

Collection::Collection(std::shared_ptr<DistanceMetric> metric, IndexConfig config)
    : metric_(std::move(metric)), config_(config) {
    if (!metric_) {
        throw std::invalid_argument("distance metric cannot be null");
    }
    engine_ = makeEngine(config_, metric_->type());
}

void Collection::addDocument(Document&& document) {
    normalizeForCosine(metric_->type(), document.embedding.data(), document.embedding.size(),
                       "document embedding");
    const std::size_t slot = ids_.size();
    engine_->add(slot, document.embedding.data(), document.embedding.size());
    if (!dimension_.has_value()) {
        dimension_ = document.embedding.size();
    }
    slot_of_.emplace(document.id, slot);
    ids_.push_back(std::move(document.id));
    metadata_.push_back(std::move(document.metadata));
}

void Collection::insert(Document document) {
    validateDocument(document);

    if (slot_of_.count(document.id) != 0) {
        throw std::invalid_argument("document id already exists");
    }

    addDocument(std::move(document));
}

void Collection::insertBatch(std::vector<Document> documents) {
    if (!documents.empty() && !documents.front().embedding.empty()) {
        engine_->reserve(ids_.size() + documents.size(), documents.front().embedding.size());
    }
    for (auto& document : documents) {
        validateDocument(document);

        if (slot_of_.count(document.id) != 0) {
            throw std::invalid_argument("document id already exists: " + document.id);
        }

        addDocument(std::move(document));
    }
}

void Collection::update(Document document) {
    validateDocument(document);

    const auto it = slot_of_.find(document.id);
    if (it == slot_of_.end()) {
        throw std::invalid_argument("document id does not exist");
    }

    const std::size_t slot = it->second;
    normalizeForCosine(metric_->type(), document.embedding.data(), document.embedding.size(),
                       "document embedding");
    if (config_.type == IndexType::Hnsw) {
        // The graph cannot change an indexed vector. A metadata-only update is
        // allowed: the (normalized) input must equal the stored vector within
        // a small absolute tolerance, which absorbs re-normalization rounding.
        constexpr float kTolerance = 1e-6F;
        const float* stored = engine_->vector(slot);
        for (std::size_t i = 0; i < document.embedding.size(); ++i) {
            if (std::fabs(stored[i] - document.embedding[i]) > kTolerance) {
                throw std::logic_error("HNSW index is insert-only: update cannot change the embedding");
            }
        }
        metadata_[slot] = std::move(document.metadata);
        return;
    }
    engine_->update(slot, document.embedding.data(), document.embedding.size());
    metadata_[slot] = std::move(document.metadata);
}

bool Collection::remove(const std::string& id) {
    if (config_.type == IndexType::Hnsw) {
        throw std::logic_error("HNSW index is insert-only: remove is not supported");
    }
    const auto it = slot_of_.find(id);
    if (it == slot_of_.end()) {
        return false;
    }

    const std::size_t slot = it->second;
    const std::size_t last = ids_.size() - 1;

    engine_->removeSwap(slot);
    slot_of_.erase(it);
    if (slot != last) {
        // The engine moved the last slot into `slot`; mirror that here.
        ids_[slot] = std::move(ids_[last]);
        metadata_[slot] = std::move(metadata_[last]);
        slot_of_[ids_[slot]] = slot;
    }
    ids_.pop_back();
    metadata_.pop_back();

    if (ids_.empty()) {
        dimension_.reset();
    }
    return true;
}

std::optional<Document> Collection::find(const std::string& id) const {
    const auto it = slot_of_.find(id);
    if (it == slot_of_.end()) {
        return std::nullopt;
    }

    const std::size_t slot = it->second;
    const float* vec = engine_->vector(slot);
    return Document{ids_[slot],
                    std::vector<float>(vec, vec + engine_->dimension()),
                    metadata_[slot]};
}

std::vector<Document> Collection::documents() const {
    std::vector<Document> docs;
    docs.reserve(ids_.size());
    const std::size_t dim = engine_->dimension();
    for (std::size_t slot = 0; slot < ids_.size(); ++slot) {
        const float* vec = engine_->vector(slot);
        docs.push_back(Document{ids_[slot], std::vector<float>(vec, vec + dim), metadata_[slot]});
    }
    return docs;
}

std::vector<SearchResult> Collection::search(const std::vector<float>& query,
                                             std::size_t top_k,
                                             const Metadata& filter) const {
    validateQuery(query);

    SlotFilter slot_filter;
    if (!filter.empty()) {
        slot_filter = [this, &filter](std::size_t slot) {
            const Metadata& meta = metadata_[slot];
            for (const auto& [key, value] : filter) {
                const auto it = meta.find(key);
                if (it == meta.end() || it->second != value) {
                    return false;
                }
            }
            return true;
        };
    }

    std::vector<float> normalized;
    const float* q = query.data();
    if (metric_->type() == MetricType::Cosine) {
        normalized = query;
        normalizeForCosine(MetricType::Cosine, normalized.data(), normalized.size(),
                           "query embedding");
        q = normalized.data();
    }

    const auto hits = engine_->search(q, query.size(), top_k,
                                      filter.empty() ? nullptr : &slot_filter);

    std::vector<SearchResult> results;
    results.reserve(hits.size());
    for (const Hit& hit : hits) {
        results.push_back(SearchResult{ids_[hit.slot], hit.score, metadata_[hit.slot]});
    }
    return results;
}

void Collection::save(const StorageEngine& engine, const std::string& path) const {
    engine.save(path, documents());
}

void Collection::load(const StorageEngine& engine, const std::string& path) {
    adopt(engine.load(path), "loaded");
}

std::vector<uint8_t> Collection::serialize(const BinaryStorage& storage) const {
    return storage.serialize(documents());
}

void Collection::deserialize(const BinaryStorage& storage, const uint8_t* data, std::size_t size) {
    adopt(storage.deserialize(data, size), "deserialized");
}

void Collection::deserialize(const BinaryStorage& storage, const std::vector<uint8_t>& bytes) {
    deserialize(storage, bytes.data(), bytes.size());
}

// Validates `docs` as a whole, then replaces the collection contents. The
// collection is left untouched if validation or construction throws.
void Collection::adopt(std::vector<Document> docs, const char* what) {
    const std::string prefix = what;
    std::optional<std::size_t> expected_dim;
    std::unordered_set<std::string> seen_ids;
    seen_ids.reserve(docs.size());

    for (const auto& doc : docs) {
        if (doc.id.empty()) {
            throw std::invalid_argument(prefix + " document id cannot be empty");
        }
        if (!seen_ids.insert(doc.id).second) {
            throw std::invalid_argument(prefix + " document has duplicate id: " + doc.id);
        }
        if (doc.embedding.empty()) {
            throw std::invalid_argument(prefix + " document embedding cannot be empty");
        }
        if (!expected_dim.has_value()) {
            expected_dim = doc.embedding.size();
        } else if (doc.embedding.size() != *expected_dim) {
            throw std::invalid_argument(prefix + " document embedding dimension mismatch");
        }
    }

    auto engine = makeEngine(config_, metric_->type());
    if (expected_dim.has_value()) {
        engine->reserve(docs.size(), *expected_dim);
    }

    std::vector<std::string> ids;
    std::vector<Metadata> metadata;
    std::unordered_map<std::string, std::size_t> slot_of;
    ids.reserve(docs.size());
    metadata.reserve(docs.size());
    slot_of.reserve(docs.size());

    for (auto& doc : docs) {
        const std::size_t slot = ids.size();
        // Stored cosine vectors are already unit length. Re-normalizing them
        // would drift by an ulp per save/load cycle, so only rescale vectors
        // that are not (e.g. files written by another tool).
        if (metric_->type() == MetricType::Cosine) {
            const float len = kernels::norm(doc.embedding.data(), doc.embedding.size());
            if (len == 0.0F || std::fabs(len - 1.0F) > 1e-5F) {
                normalizeForCosine(MetricType::Cosine, doc.embedding.data(), doc.embedding.size(),
                                   "stored document embedding");
            }
        }
        engine->add(slot, doc.embedding.data(), doc.embedding.size());
        slot_of.emplace(doc.id, slot);
        ids.push_back(std::move(doc.id));
        metadata.push_back(std::move(doc.metadata));
    }

    engine_ = std::move(engine);
    ids_ = std::move(ids);
    metadata_ = std::move(metadata);
    slot_of_ = std::move(slot_of);
    dimension_ = expected_dim;
}

std::size_t Collection::size() const noexcept { return ids_.size(); }

std::optional<std::size_t> Collection::dimension() const noexcept {
    return dimension_;
}

const DistanceMetric& Collection::metric() const noexcept {
    return *metric_;
}

void Collection::setEfSearch(std::size_t ef) {
    if (config_.type != IndexType::Hnsw) {
        return;
    }
    static_cast<HnswSearch&>(*engine_).setEfSearch(ef);
    config_.hnsw.ef_search = ef;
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

}  // namespace lattice
