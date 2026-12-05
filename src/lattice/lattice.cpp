#include <lattice/lattice.hpp>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace lattice {

namespace {

constexpr char kDbMagic[4] = {'L', 'A', 'T', 'D'};
// v1: name, metric, collection bytes.
// v2: adds the IndexConfig after the metric (index type, M, ef_construction,
//     ef_search, seed, heuristic). v1 files load as Flat collections.
constexpr uint32_t kDbVersion = 2;

template <typename T>
void writeRaw(std::ostream& out, const T& val) {
    out.write(reinterpret_cast<const char*>(&val), sizeof(T));
}

template <typename T>
void readRaw(std::istream& in, T& val) {
    in.read(reinterpret_cast<char*>(&val), sizeof(T));
    if (!in) {
        throw std::runtime_error("corrupted or truncated database stream while reading field");
    }
}

void writeString(std::ostream& out, const std::string& str) {
    auto len = static_cast<uint32_t>(str.size());
    writeRaw(out, len);
    if (len > 0) {
        out.write(str.data(), len);
    }
}

std::string readString(std::istream& in) {
    uint32_t len = 0;
    readRaw(in, len);
    std::string str(len, '\0');
    if (len > 0) {
        in.read(&str[0], len);
        if (!in) {
            throw std::runtime_error("corrupted or truncated database stream while reading string");
        }
    }
    return str;
}

void writeIndexConfig(std::ostream& out, const IndexConfig& config) {
    writeRaw(out, static_cast<uint32_t>(config.type));
    writeRaw(out, static_cast<uint64_t>(config.hnsw.M));
    writeRaw(out, static_cast<uint64_t>(config.hnsw.ef_construction));
    writeRaw(out, static_cast<uint64_t>(config.hnsw.ef_search));
    writeRaw(out, static_cast<uint64_t>(config.hnsw.seed));
    writeRaw(out, static_cast<uint8_t>(config.hnsw.heuristic ? 1 : 0));
}

IndexConfig readIndexConfig(std::istream& in) {
    IndexConfig config;
    uint32_t type = 0;
    uint64_t m = 0, ef_c = 0, ef_s = 0, seed = 0;
    uint8_t heuristic = 0;
    readRaw(in, type);
    readRaw(in, m);
    readRaw(in, ef_c);
    readRaw(in, ef_s);
    readRaw(in, seed);
    readRaw(in, heuristic);
    if (type > static_cast<uint32_t>(IndexType::Hnsw)) {
        throw std::runtime_error("unknown index type: " + std::to_string(type));
    }
    config.type = static_cast<IndexType>(type);
    config.hnsw.M = static_cast<std::size_t>(m);
    config.hnsw.ef_construction = static_cast<std::size_t>(ef_c);
    config.hnsw.ef_search = static_cast<std::size_t>(ef_s);
    config.hnsw.seed = seed;
    config.hnsw.heuristic = heuristic != 0;
    return config;
}

std::shared_ptr<DistanceMetric> createMetricFromType(MetricType type) {
    switch (type) {
        case MetricType::Cosine:
            return std::make_shared<CosineSimilarity>();
        case MetricType::Euclidean:
            return std::make_shared<EuclideanDistance>();
        case MetricType::DotProduct:
            return std::make_shared<DotProductDistance>();
    }
    throw std::runtime_error("unknown metric type: " + std::to_string(static_cast<int>(type)));
}

}  // namespace

Collection& Lattice::createCollection(const std::string& name,
                                      std::shared_ptr<DistanceMetric> metric,
                                      IndexConfig config) {
    if (name.empty()) {
        throw std::invalid_argument("collection name cannot be empty");
    }

    if (hasCollection(name)) {
        throw std::invalid_argument("collection already exists: " + name);
    }

    auto [it, inserted] = collections_.emplace(name, Collection(std::move(metric), config));
    return it->second;
}

Collection& Lattice::getCollection(const std::string& name) {
    auto it = collections_.find(name);
    if (it == collections_.end()) {
        throw std::invalid_argument("collection not found: " + name);
    }
    return it->second;
}

const Collection& Lattice::getCollection(const std::string& name) const {
    auto it = collections_.find(name);
    if (it == collections_.end()) {
        throw std::invalid_argument("collection not found: " + name);
    }
    return it->second;
}

bool Lattice::hasCollection(const std::string& name) const {
    return collections_.find(name) != collections_.end();
}

bool Lattice::dropCollection(const std::string& name) {
    return collections_.erase(name) > 0;
}

std::vector<std::string> Lattice::listCollections() const {
    std::vector<std::string> names;
    names.reserve(collections_.size());
    for (const auto& [name, _] : collections_) {
        names.push_back(name);
    }
    return names;
}

std::size_t Lattice::collectionCount() const noexcept {
    return collections_.size();
}

std::vector<uint8_t> Lattice::exportDatabase() const {
    std::ostringstream out(std::ios::binary);
    out.write(kDbMagic, 4);
    writeRaw(out, kDbVersion);

    auto count = static_cast<uint32_t>(collections_.size());
    writeRaw(out, count);

    BinaryStorage storage;
    for (const auto& [name, col] : collections_) {
        writeString(out, name);

        auto metric_type = static_cast<uint32_t>(col.metric().type());
        writeRaw(out, metric_type);
        writeIndexConfig(out, col.indexConfig());

        auto col_bytes = col.serialize(storage);
        auto col_len = static_cast<uint32_t>(col_bytes.size());
        writeRaw(out, col_len);
        if (col_len > 0) {
            out.write(reinterpret_cast<const char*>(col_bytes.data()), col_len);
        }
    }

    const std::string str = out.str();
    return std::vector<uint8_t>(str.begin(), str.end());
}

void Lattice::importDatabase(const uint8_t* data, std::size_t size) {
    if (data == nullptr || size == 0) {
        throw std::runtime_error("cannot import database from null or empty buffer");
    }

    std::string str(reinterpret_cast<const char*>(data), size);
    std::istringstream in(str, std::ios::binary);

    char magic[4];
    in.read(magic, 4);
    if (!in || magic[0] != kDbMagic[0] || magic[1] != kDbMagic[1] ||
        magic[2] != kDbMagic[2] || magic[3] != kDbMagic[3]) {
        throw std::runtime_error("invalid database magic header");
    }

    uint32_t version = 0;
    readRaw(in, version);
    if (version != 1 && version != kDbVersion) {
        throw std::runtime_error("unsupported database version: " + std::to_string(version));
    }

    uint32_t count = 0;
    readRaw(in, count);

    BinaryStorage storage;
    std::unordered_map<std::string, Collection> new_collections;

    for (uint32_t i = 0; i < count; ++i) {
        std::string name = readString(in);

        uint32_t metric_val = 0;
        readRaw(in, metric_val);
        auto metric = createMetricFromType(static_cast<MetricType>(metric_val));

        IndexConfig config;  // v1 files carry no index config: Flat
        if (version >= 2) {
            config = readIndexConfig(in);
        }

        uint32_t col_len = 0;
        readRaw(in, col_len);

        std::vector<uint8_t> col_bytes(col_len);
        if (col_len > 0) {
            in.read(reinterpret_cast<char*>(col_bytes.data()), col_len);
            if (!in) {
                throw std::runtime_error("corrupted database file reading collection: " + name);
            }
        }

        Collection col(metric, config);
        if (col_len > 0) {
            col.deserialize(storage, col_bytes);
        }

        new_collections.emplace(std::move(name), std::move(col));
    }

    collections_ = std::move(new_collections);
}

void Lattice::importDatabase(const std::vector<uint8_t>& bytes) {
    importDatabase(bytes.data(), bytes.size());
}

void Lattice::save(const std::string& path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        throw std::runtime_error("failed to open file for writing database: " + path);
    }
    auto bytes = exportDatabase();
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (!out) {
        throw std::runtime_error("failed to complete writing database to file: " + path);
    }
}

void Lattice::load(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        throw std::runtime_error("failed to open file for reading database: " + path);
    }
    auto size = static_cast<std::size_t>(in.tellg());
    in.seekg(0, std::ios::beg);

    std::vector<uint8_t> bytes(size);
    if (size > 0) {
        in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
        if (!in) {
            throw std::runtime_error("failed reading database file: " + path);
        }
    }

    importDatabase(bytes);
}

}  // namespace lattice
