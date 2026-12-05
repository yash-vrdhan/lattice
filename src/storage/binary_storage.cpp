#include <lattice/storage/binary_storage.hpp>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace lattice {

namespace {

constexpr char kMagic[4] = {'L', 'A', 'T', 'C'};
constexpr uint32_t kCurrentVersion = 1;

template <typename T>
void writeRaw(std::ostream& out, const T& val) {
    out.write(reinterpret_cast<const char*>(&val), sizeof(T));
}

template <typename T>
void readRaw(std::istream& in, T& val) {
    in.read(reinterpret_cast<char*>(&val), sizeof(T));
    if (!in) {
        throw std::runtime_error("corrupted or truncated data while reading field");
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
            throw std::runtime_error("corrupted or truncated data while reading string");
        }
    }
    return str;
}

void serializeToStream(std::ostream& out, const std::vector<Document>& documents) {
    out.write(kMagic, 4);
    writeRaw(out, kCurrentVersion);

    auto count = static_cast<uint32_t>(documents.size());
    writeRaw(out, count);

    for (const auto& doc : documents) {
        writeString(out, doc.id);

        auto dim = static_cast<uint32_t>(doc.embedding.size());
        writeRaw(out, dim);
        if (dim > 0) {
            out.write(reinterpret_cast<const char*>(doc.embedding.data()),
                      static_cast<std::streamsize>(dim * sizeof(float)));
        }

        auto meta_count = static_cast<uint32_t>(doc.metadata.size());
        writeRaw(out, meta_count);
        for (const auto& [key, value] : doc.metadata) {
            writeString(out, key);
            writeString(out, value);
        }
    }
}

std::vector<Document> deserializeFromStream(std::istream& in) {
    char magic[4];
    in.read(magic, 4);
    if (!in || magic[0] != kMagic[0] || magic[1] != kMagic[1] ||
        magic[2] != kMagic[2] || magic[3] != kMagic[3]) {
        throw std::runtime_error("invalid magic header");
    }

    uint32_t version = 0;
    readRaw(in, version);
    if (version != kCurrentVersion) {
        throw std::runtime_error("unsupported file version: " + std::to_string(version));
    }

    uint32_t count = 0;
    readRaw(in, count);

    std::vector<Document> documents;
    documents.reserve(count);

    for (uint32_t i = 0; i < count; ++i) {
        Document doc;
        doc.id = readString(in);

        uint32_t dim = 0;
        readRaw(in, dim);
        doc.embedding.resize(dim);
        if (dim > 0) {
            in.read(reinterpret_cast<char*>(doc.embedding.data()),
                    static_cast<std::streamsize>(dim * sizeof(float)));
            if (!in) {
                throw std::runtime_error("corrupted or truncated data while reading embedding");
            }
        }

        uint32_t meta_count = 0;
        readRaw(in, meta_count);
        for (uint32_t m = 0; m < meta_count; ++m) {
            std::string key = readString(in);
            std::string val = readString(in);
            doc.metadata.emplace(std::move(key), std::move(val));
        }

        documents.push_back(std::move(doc));
    }

    return documents;
}

}  // namespace

std::vector<uint8_t> BinaryStorage::serialize(const std::vector<Document>& documents) const {
    std::ostringstream out(std::ios::binary);
    serializeToStream(out, documents);
    const std::string str = out.str();
    return std::vector<uint8_t>(str.begin(), str.end());
}

std::vector<Document> BinaryStorage::deserialize(const uint8_t* data, std::size_t size) const {
    if (data == nullptr || size == 0) {
        throw std::runtime_error("cannot deserialize from null or empty buffer");
    }
    std::string str(reinterpret_cast<const char*>(data), size);
    std::istringstream in(str, std::ios::binary);
    return deserializeFromStream(in);
}

std::vector<Document> BinaryStorage::deserialize(const std::vector<uint8_t>& bytes) const {
    return deserialize(bytes.data(), bytes.size());
}

void BinaryStorage::save(const std::string& path,
                         const std::vector<Document>& documents) const {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        throw std::runtime_error("failed to open file for writing: " + path);
    }
    serializeToStream(out, documents);
    if (!out) {
        throw std::runtime_error("failed to complete writing to file: " + path);
    }
}

std::vector<Document> BinaryStorage::load(const std::string& path) const {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        throw std::runtime_error("failed to open file for reading: " + path);
    }
    try {
        return deserializeFromStream(in);
    } catch (const std::exception& ex) {
        throw std::runtime_error(std::string(ex.what()) + " in file: " + path);
    }
}

}  // namespace lattice
