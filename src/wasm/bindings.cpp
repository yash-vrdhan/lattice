#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <lattice/lattice.hpp>

namespace {

// Helper: Convert JS Array or Float32Array to std::vector<float>
std::vector<float> jsToFloatVector(const emscripten::val& val) {
    std::vector<float> result;
    if (val.isNull() || val.isUndefined()) {
        return result;
    }

    const auto len = val["length"].as<unsigned>();
    result.resize(len);

    // If it's a Float32Array, we can read memory directly or copy element-by-element
    for (unsigned i = 0; i < len; ++i) {
        result[i] = val[i].as<float>();
    }
    return result;
}

// Helper: Convert JS object to lattice::Metadata
lattice::Metadata jsToMetadata(const emscripten::val& val) {
    lattice::Metadata meta;
    if (val.isNull() || val.isUndefined() || !val.isObject()) {
        return meta;
    }

    const auto keys = emscripten::val::global("Object")["keys"](val);
    const auto len = keys["length"].as<unsigned>();
    for (unsigned i = 0; i < len; ++i) {
        std::string key = keys[i].as<std::string>();
        std::string value = val[key].as<std::string>();
        meta.emplace(std::move(key), std::move(value));
    }
    return meta;
}

// Helper: Convert lattice::Metadata to JS object
emscripten::val metadataToJs(const lattice::Metadata& meta) {
    emscripten::val obj = emscripten::val::object();
    for (const auto& [k, v] : meta) {
        obj.set(k, v);
    }
    return obj;
}

// Helper: Convert std::vector<uint8_t> to Uint8Array in JS
emscripten::val bytesToUint8Array(const std::vector<uint8_t>& bytes) {
    if (bytes.empty()) {
        return emscripten::val::global("Uint8Array").new_(0);
    }
    return emscripten::val(
        emscripten::typed_memory_view(bytes.size(), bytes.data())
    );
}

// Helper: Convert JS Uint8Array to std::vector<uint8_t>
std::vector<uint8_t> uint8ArrayToBytes(const emscripten::val& val) {
    std::vector<uint8_t> result;
    if (val.isNull() || val.isUndefined()) {
        return result;
    }
    const auto len = val["byteLength"].as<unsigned>();
    result.resize(len);
    for (unsigned i = 0; i < len; ++i) {
        result[i] = val[i].as<uint8_t>();
    }
    return result;
}

std::shared_ptr<lattice::DistanceMetric> parseMetric(const std::string& metric_name) {
    if (metric_name == "euclidean" || metric_name == "l2") {
        return std::make_shared<lattice::EuclideanDistance>();
    }
    if (metric_name == "dot" || metric_name == "dot_product") {
        return std::make_shared<lattice::DotProductDistance>();
    }
    return std::make_shared<lattice::CosineSimilarity>();
}

}  // namespace

namespace lattice {

class CollectionWasm {
public:
    explicit CollectionWasm(Collection* collection) : col_(collection) {}

    void insert(const std::string& id,
                const emscripten::val& embedding_val,
                const emscripten::val& metadata_val) {
        col_->insert({
            id,
            jsToFloatVector(embedding_val),
            jsToMetadata(metadata_val)
        });
    }

    void insertBatch(const emscripten::val& docs_array) {
        const auto len = docs_array["length"].as<unsigned>();
        std::vector<Document> docs;
        docs.reserve(len);
        for (unsigned i = 0; i < len; ++i) {
            emscripten::val item = docs_array[i];
            docs.push_back({
                item["id"].as<std::string>(),
                jsToFloatVector(item["embedding"]),
                jsToMetadata(item["metadata"])
            });
        }
        col_->insertBatch(std::move(docs));
    }

    bool remove(const std::string& id) {
        return col_->remove(id);
    }

    emscripten::val find(const std::string& id) const {
        const auto found = col_->find(id);
        if (!found) {
            return emscripten::val::null();
        }
        const auto* doc = &*found;
        emscripten::val obj = emscripten::val::object();
        obj.set("id", doc->id);
        obj.set("metadata", metadataToJs(doc->metadata));
        emscripten::val emb = emscripten::val::array();
        for (std::size_t i = 0; i < doc->embedding.size(); ++i) {
            emb.set(i, doc->embedding[i]);
        }
        obj.set("embedding", emb);
        return obj;
    }

    emscripten::val search(const emscripten::val& query_val,
                           std::size_t top_k,
                           const emscripten::val& filter_val) const {
        auto query = jsToFloatVector(query_val);
        auto filter = jsToMetadata(filter_val);
        auto results = col_->search(query, top_k, filter);

        emscripten::val arr = emscripten::val::array();
        for (std::size_t i = 0; i < results.size(); ++i) {
            emscripten::val item = emscripten::val::object();
            item.set("id", results[i].id);
            item.set("score", results[i].score);
            item.set("metadata", metadataToJs(results[i].metadata));
            arr.set(i, item);
        }
        return arr;
    }

    emscripten::val serialize() const {
        BinaryStorage storage;
        return bytesToUint8Array(col_->serialize(storage));
    }

    void deserialize(const emscripten::val& uint8_val) {
        BinaryStorage storage;
        auto bytes = uint8ArrayToBytes(uint8_val);
        col_->deserialize(storage, bytes);
    }

    std::size_t size() const { return col_->size(); }

    emscripten::val dimension() const {
        auto dim = col_->dimension();
        if (dim.has_value()) {
            return emscripten::val(*dim);
        }
        return emscripten::val::null();
    }

    std::string metricType() const {
        switch (col_->metric().type()) {
            case MetricType::Cosine: return "cosine";
            case MetricType::Euclidean: return "euclidean";
            case MetricType::DotProduct: return "dot_product";
        }
        return "cosine";
    }

private:
    Collection* col_;
};

class LatticeWasm {
public:
    LatticeWasm() = default;

    CollectionWasm createCollection(const std::string& name, const std::string& metric_name) {
        auto& col = db_.createCollection(name, parseMetric(metric_name));
        return CollectionWasm(&col);
    }

    CollectionWasm getCollection(const std::string& name) {
        return CollectionWasm(&db_.getCollection(name));
    }

    bool hasCollection(const std::string& name) const {
        return db_.hasCollection(name);
    }

    bool dropCollection(const std::string& name) {
        return db_.dropCollection(name);
    }

    std::vector<std::string> listCollections() const {
        return db_.listCollections();
    }

    std::size_t collectionCount() const {
        return db_.collectionCount();
    }

    emscripten::val exportDatabase() const {
        return bytesToUint8Array(db_.exportDatabase());
    }

    void importDatabase(const emscripten::val& uint8_val) {
        auto bytes = uint8ArrayToBytes(uint8_val);
        db_.importDatabase(bytes);
    }

private:
    Lattice db_;
};

}  // namespace lattice

EMSCRIPTEN_BINDINGS(lattice_module) {
    emscripten::register_vector<std::string>("StringVector");

    emscripten::class_<lattice::CollectionWasm>("Collection")
        .function("insert", &lattice::CollectionWasm::insert)
        .function("insertBatch", &lattice::CollectionWasm::insertBatch)
        .function("remove", &lattice::CollectionWasm::remove)
        .function("find", &lattice::CollectionWasm::find)
        .function("search", &lattice::CollectionWasm::search)
        .function("serialize", &lattice::CollectionWasm::serialize)
        .function("deserialize", &lattice::CollectionWasm::deserialize)
        .function("size", &lattice::CollectionWasm::size)
        .function("dimension", &lattice::CollectionWasm::dimension)
        .function("metricType", &lattice::CollectionWasm::metricType);

    emscripten::class_<lattice::LatticeWasm>("Lattice")
        .constructor<>()
        .function("createCollection", &lattice::LatticeWasm::createCollection)
        .function("getCollection", &lattice::LatticeWasm::getCollection)
        .function("hasCollection", &lattice::LatticeWasm::hasCollection)
        .function("dropCollection", &lattice::LatticeWasm::dropCollection)
        .function("listCollections", &lattice::LatticeWasm::listCollections)
        .function("collectionCount", &lattice::LatticeWasm::collectionCount)
        .function("exportDatabase", &lattice::LatticeWasm::exportDatabase)
        .function("importDatabase", &lattice::LatticeWasm::importDatabase);
}
