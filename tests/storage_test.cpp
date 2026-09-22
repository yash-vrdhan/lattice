#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include <lattice/collection.hpp>
#include <lattice/storage/binary_storage.hpp>
#include <lattice/storage/memory_storage.hpp>

namespace {

bool almostEqual(float lhs, float rhs, float epsilon = 1e-5F) {
    return std::fabs(lhs - rhs) < epsilon;
}

void testBinarySaveAndLoad() {
    const std::string test_path = "test_binary_roundtrip.latc";
    std::filesystem::remove(test_path);

    lattice::BinaryStorage storage;
    std::vector<lattice::Document> docs = {
        {"doc-1", {0.1F, 0.2F, 0.3F}, {{"tag", "news"}, {"author", "alice"}}},
        {"doc-2", {0.4F, 0.5F, 0.6F}, {{"tag", "tech"}, {"year", "2026"}}},
        {"doc-3", {0.7F, 0.8F, 0.9F}, {}}
    };

    storage.save(test_path, docs);

    auto loaded = storage.load(test_path);
    assert(loaded.size() == 3);

    for (std::size_t i = 0; i < docs.size(); ++i) {
        assert(loaded[i].id == docs[i].id);
        assert(loaded[i].embedding.size() == docs[i].embedding.size());
        for (std::size_t j = 0; j < docs[i].embedding.size(); ++j) {
            assert(almostEqual(loaded[i].embedding[j], docs[i].embedding[j]));
        }
        assert(loaded[i].metadata == docs[i].metadata);
    }

    std::filesystem::remove(test_path);
}

void testBinaryEmptyCollection() {
    const std::string test_path = "test_binary_empty.latc";
    std::filesystem::remove(test_path);

    lattice::BinaryStorage storage;
    std::vector<lattice::Document> docs;

    storage.save(test_path, docs);

    auto loaded = storage.load(test_path);
    assert(loaded.empty());

    std::filesystem::remove(test_path);
}

void testBinaryCorruptMagic() {
    const std::string test_path = "test_corrupt_magic.latc";
    {
        std::ofstream out(test_path, std::ios::binary);
        out.write("BAD!", 4);
        uint32_t ver = 1;
        out.write(reinterpret_cast<const char*>(&ver), sizeof(ver));
        uint32_t count = 0;
        out.write(reinterpret_cast<const char*>(&count), sizeof(count));
    }

    lattice::BinaryStorage storage;
    bool threw = false;
    try {
        storage.load(test_path);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    assert(threw);

    std::filesystem::remove(test_path);
}

void testBinaryNonExistentFile() {
    lattice::BinaryStorage storage;
    bool threw = false;
    try {
        storage.load("non_existent_file_xyz.latc");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    assert(threw);
}

void testBinaryMetadataPreserved() {
    const std::string test_path = "test_metadata.latc";
    std::filesystem::remove(test_path);

    lattice::BinaryStorage storage;
    std::vector<lattice::Document> docs = {
        {"doc-special", {1.0F}, {{"key with spaces", "value with spaces\nand newlines"}, {"empty_val", ""}, {"", "empty_key"}}}
    };

    storage.save(test_path, docs);
    auto loaded = storage.load(test_path);
    assert(loaded.size() == 1);
    assert(loaded[0].metadata == docs[0].metadata);

    std::filesystem::remove(test_path);
}

void testMemorySaveAndLoad() {
    lattice::MemoryStorage storage;
    std::vector<lattice::Document> docs = {
        {"mem-1", {1.0F, 0.0F}, {{"type", "mem"}}}
    };

    storage.save("virtual_path_1", docs);
    auto loaded = storage.load("virtual_path_1");
    assert(loaded.size() == 1);
    assert(loaded[0].id == "mem-1");
    assert(almostEqual(loaded[0].embedding[0], 1.0F));

    bool threw = false;
    try {
        storage.load("unknown_path");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    assert(threw);

    storage.clear();
    threw = false;
    try {
        storage.load("virtual_path_1");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    assert(threw);
}

void testCollectionSaveLoad() {
    const std::string test_path = "test_collection_saveload.latc";
    std::filesystem::remove(test_path);

    lattice::Collection col1;
    col1.insert({"doc-a", {1.0F, 0.0F}, {{"topic", "alpha"}}});
    col1.insert({"doc-b", {0.0F, 1.0F}, {{"topic", "beta"}}});
    col1.insert({"doc-c", {0.7F, 0.3F}, {{"topic", "gamma"}}});

    lattice::BinaryStorage storage;
    col1.save(storage, test_path);

    lattice::Collection col2;
    col2.load(storage, test_path);

    assert(col2.size() == 3);
    assert(col2.dimension().has_value() && *col2.dimension() == 2);
    assert(col2.find("doc-a") != nullptr);
    assert(col2.find("doc-b") != nullptr);
    assert(col2.find("doc-c") != nullptr);
    assert(col2.find("doc-a")->metadata.at("topic") == "alpha");

    // Verify search produces identical results
    auto results1 = col1.search({1.0F, 0.0F}, 2);
    auto results2 = col2.search({1.0F, 0.0F}, 2);
    assert(results1.size() == results2.size());
    for (std::size_t i = 0; i < results1.size(); ++i) {
        assert(results1[i].id == results2[i].id);
        assert(almostEqual(results1[i].score, results2[i].score));
        assert(results1[i].metadata == results2[i].metadata);
    }

    std::filesystem::remove(test_path);
}

}  // namespace

int main() {
    testBinarySaveAndLoad();
    testBinaryEmptyCollection();
    testBinaryCorruptMagic();
    testBinaryNonExistentFile();
    testBinaryMetadataPreserved();
    testMemorySaveAndLoad();
    testCollectionSaveLoad();
    std::cout << "All storage tests passed!" << std::endl;
    return 0;
}
