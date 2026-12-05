// Plain C API over lattice::Collection for WebAssembly (no embind).
// Every function catches all exceptions and records the message, which JS reads
// with lattice_last_error(). Handles are positive ints; 0 / -1 signal errors.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <emscripten/emscripten.h>

#include <lattice/collection.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>
#include <lattice/storage/binary_storage.hpp>

namespace {

struct Handle {
    std::unique_ptr<lattice::Collection> col;
    std::size_t dim = 0;
};

std::unordered_map<int, Handle> g_handles;
int g_next_handle = 1;
std::string g_last_error;

Handle& get(int h) {
    const auto it = g_handles.find(h);
    if (it == g_handles.end()) throw std::invalid_argument("invalid handle");
    return it->second;
}

template <typename F>
int guarded(F&& fn, int on_error) {
    try {
        return fn();
    } catch (const std::exception& e) {
        g_last_error = e.what();
    } catch (...) {
        g_last_error = "unknown error";
    }
    return on_error;
}

}  // namespace

extern "C" {

// metric: 0 cosine, 1 l2, 2 dot. index: 0 flat, 1 hnsw. Returns handle > 0, or 0 on error.
EMSCRIPTEN_KEEPALIVE
int lattice_create(int dim, int metric, int index, int M, int ef_construction, int seed) {
    return guarded(
        [&] {
            if (dim <= 0) throw std::invalid_argument("dim must be positive");
            std::shared_ptr<lattice::DistanceMetric> m;
            switch (metric) {
                case 0: m = std::make_shared<lattice::CosineSimilarity>(); break;
                case 1: m = std::make_shared<lattice::EuclideanDistance>(); break;
                case 2: m = std::make_shared<lattice::DotProductDistance>(); break;
                default: throw std::invalid_argument("unknown metric");
            }
            lattice::IndexConfig cfg;
            if (index == 1) {
                cfg.type = lattice::IndexType::Hnsw;
                if (M > 0) cfg.hnsw.M = static_cast<std::size_t>(M);
                if (ef_construction > 0) cfg.hnsw.ef_construction = static_cast<std::size_t>(ef_construction);
                cfg.hnsw.seed = static_cast<std::uint64_t>(static_cast<std::uint32_t>(seed));
            } else if (index != 0) {
                throw std::invalid_argument("unknown index type");
            }
            const int h = g_next_handle++;
            Handle entry;
            entry.col = std::make_unique<lattice::Collection>(std::move(m), cfg);
            entry.dim = static_cast<std::size_t>(dim);
            g_handles.emplace(h, std::move(entry));
            return h;
        },
        0);
}

EMSCRIPTEN_KEEPALIVE
void lattice_destroy(int h) { g_handles.erase(h); }

EMSCRIPTEN_KEEPALIVE
int lattice_add(int h, const char* id, const float* vec) {
    return guarded(
        [&] {
            Handle& e = get(h);
            e.col->insert({id, std::vector<float>(vec, vec + e.dim), {}});
            return 0;
        },
        -1);
}

// ids: n NUL-terminated strings back to back; vecs: n * dim floats. Returns n or -1.
// On error the documents before the failing one stay inserted.
EMSCRIPTEN_KEEPALIVE
int lattice_add_batch(int h, int n, const char* ids, const float* vecs) {
    return guarded(
        [&] {
            Handle& e = get(h);
            if (n < 0) throw std::invalid_argument("negative count");
            std::vector<lattice::Document> docs;
            docs.reserve(static_cast<std::size_t>(n));
            for (int i = 0; i < n; ++i) {
                const std::size_t len = std::strlen(ids);
                const float* v = vecs + static_cast<std::size_t>(i) * e.dim;
                docs.push_back({std::string(ids, len), std::vector<float>(v, v + e.dim), {}});
                ids += len + 1;
            }
            e.col->insertBatch(std::move(docs));
            return n;
        },
        -1);
}

// Writes up to k results. out_ids receives NUL-terminated ids back to back
// (needs out_ids_cap bytes), out_scores receives k floats. ef_search <= 0 keeps
// the current value. Returns the result count or -1.
EMSCRIPTEN_KEEPALIVE
int lattice_search(int h, const float* q, int k, int ef_search, char* out_ids, int out_ids_cap,
                   float* out_scores) {
    return guarded(
        [&] {
            Handle& e = get(h);
            if (k <= 0) throw std::invalid_argument("k must be positive");
            if (ef_search > 0) e.col->setEfSearch(static_cast<std::size_t>(ef_search));
            const auto res = e.col->search(std::vector<float>(q, q + e.dim), static_cast<std::size_t>(k));
            std::size_t off = 0;
            for (std::size_t i = 0; i < res.size(); ++i) {
                const std::string& id = res[i].id;
                if (off + id.size() + 1 > static_cast<std::size_t>(out_ids_cap)) {
                    throw std::length_error("out_ids buffer too small");
                }
                std::memcpy(out_ids + off, id.c_str(), id.size() + 1);
                off += id.size() + 1;
                out_scores[i] = res[i].score;
            }
            return static_cast<int>(res.size());
        },
        -1);
}

EMSCRIPTEN_KEEPALIVE
int lattice_size(int h) {
    return guarded([&] { return static_cast<int>(get(h).col->size()); }, -1);
}

EMSCRIPTEN_KEEPALIVE
int lattice_dim(int h) {
    return guarded([&] { return static_cast<int>(get(h).dim); }, -1);
}

// Serializes to a malloc'd buffer (*out_ptr, free with lattice_free). Returns length or -1.
EMSCRIPTEN_KEEPALIVE
int lattice_serialize(int h, uint8_t** out_ptr) {
    return guarded(
        [&] {
            lattice::BinaryStorage storage;
            const auto bytes = get(h).col->serialize(storage);
            auto* p = static_cast<uint8_t*>(std::malloc(bytes.empty() ? 1 : bytes.size()));
            if (!p) throw std::bad_alloc();
            if (!bytes.empty()) std::memcpy(p, bytes.data(), bytes.size());
            *out_ptr = p;
            return static_cast<int>(bytes.size());
        },
        -1);
}

// Replaces the collection contents (index config of the handle is kept; the
// graph is rebuilt from the stored vectors). Returns 0 or -1.
EMSCRIPTEN_KEEPALIVE
int lattice_deserialize(int h, const uint8_t* data, int len) {
    return guarded(
        [&] {
            Handle& e = get(h);
            lattice::BinaryStorage storage;
            e.col->deserialize(storage, data, static_cast<std::size_t>(len));
            if (const auto d = e.col->dimension()) e.dim = *d;
            return 0;
        },
        -1);
}

EMSCRIPTEN_KEEPALIVE
void lattice_free(void* p) { std::free(p); }

EMSCRIPTEN_KEEPALIVE
const char* lattice_last_error(void) { return g_last_error.c_str(); }

}  // extern "C"
