#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <lattice/collection.hpp>
#include <lattice/storage/binary_storage.hpp>
#include <lattice/storage/memory_storage.hpp>

#include "test_util.hpp"

using Catch::Approx;

TEST_CASE("binary storage round trip", "[storage]") {
    lattice_test::TempFile file("binary_roundtrip.latc");

    lattice::BinaryStorage storage;
    std::vector<lattice::Document> docs = {
        {"doc-1", {0.1F, 0.2F, 0.3F}, {{"tag", "news"}, {"author", "alice"}}},
        {"doc-2", {0.4F, 0.5F, 0.6F}, {{"tag", "tech"}, {"year", "2026"}}},
        {"doc-3", {0.7F, 0.8F, 0.9F}, {}}};

    storage.save(file.str(), docs);

    auto loaded = storage.load(file.str());
    REQUIRE(loaded.size() == 3);

    for (std::size_t i = 0; i < docs.size(); ++i) {
        CHECK(loaded[i].id == docs[i].id);
        REQUIRE(loaded[i].embedding.size() == docs[i].embedding.size());
        for (std::size_t j = 0; j < docs[i].embedding.size(); ++j) {
            CHECK(loaded[i].embedding[j] == Approx(docs[i].embedding[j]).margin(1e-5));
        }
        CHECK(loaded[i].metadata == docs[i].metadata);
    }
}

TEST_CASE("binary storage empty collection", "[storage]") {
    lattice_test::TempFile file("binary_empty.latc");

    lattice::BinaryStorage storage;
    std::vector<lattice::Document> docs;
    storage.save(file.str(), docs);

    CHECK(storage.load(file.str()).empty());
}

TEST_CASE("binary storage rejects corrupt magic", "[storage]") {
    lattice_test::TempFile file("corrupt_magic.latc");
    {
        std::ofstream out(file.str(), std::ios::binary);
        out.write("BAD!", 4);
        std::uint32_t ver = 1;
        out.write(reinterpret_cast<const char*>(&ver), sizeof(ver));
        std::uint32_t count = 0;
        out.write(reinterpret_cast<const char*>(&count), sizeof(count));
    }

    lattice::BinaryStorage storage;
    CHECK_THROWS_AS(storage.load(file.str()), std::runtime_error);
}

TEST_CASE("binary storage missing file", "[storage]") {
    lattice::BinaryStorage storage;
    CHECK_THROWS_AS(storage.load("non_existent_file_xyz.latc"), std::runtime_error);
}

TEST_CASE("binary storage preserves awkward metadata", "[storage]") {
    lattice_test::TempFile file("metadata.latc");

    lattice::BinaryStorage storage;
    std::vector<lattice::Document> docs = {
        {"doc-special",
         {1.0F},
         {{"key with spaces", "value with spaces\nand newlines"},
          {"empty_val", ""},
          {"", "empty_key"}}}};

    storage.save(file.str(), docs);
    auto loaded = storage.load(file.str());
    REQUIRE(loaded.size() == 1);
    CHECK(loaded[0].metadata == docs[0].metadata);
}

TEST_CASE("memory storage", "[storage]") {
    lattice::MemoryStorage storage;
    std::vector<lattice::Document> docs = {{"mem-1", {1.0F, 0.0F}, {{"type", "mem"}}}};

    storage.save("virtual_path_1", docs);
    auto loaded = storage.load("virtual_path_1");
    REQUIRE(loaded.size() == 1);
    CHECK(loaded[0].id == "mem-1");
    CHECK(loaded[0].embedding[0] == Approx(1.0F).margin(1e-5));

    CHECK_THROWS_AS(storage.load("unknown_path"), std::runtime_error);

    storage.clear();
    CHECK_THROWS_AS(storage.load("virtual_path_1"), std::runtime_error);
}

TEST_CASE("collection save and load", "[storage]") {
    lattice_test::TempFile file("collection_saveload.latc");

    lattice::Collection col1;
    col1.insert({"doc-a", {1.0F, 0.0F}, {{"topic", "alpha"}}});
    col1.insert({"doc-b", {0.0F, 1.0F}, {{"topic", "beta"}}});
    col1.insert({"doc-c", {0.7F, 0.3F}, {{"topic", "gamma"}}});

    lattice::BinaryStorage storage;
    col1.save(storage, file.str());

    lattice::Collection col2;
    col2.load(storage, file.str());

    CHECK(col2.size() == 3);
    REQUIRE(col2.dimension().has_value());
    CHECK(*col2.dimension() == 2);
    REQUIRE(col2.find("doc-a").has_value());
    CHECK(col2.find("doc-b").has_value());
    CHECK(col2.find("doc-c").has_value());
    CHECK(col2.find("doc-a")->metadata.at("topic") == "alpha");

    auto results1 = col1.search({1.0F, 0.0F}, 2);
    auto results2 = col2.search({1.0F, 0.0F}, 2);
    REQUIRE(results1.size() == results2.size());
    for (std::size_t i = 0; i < results1.size(); ++i) {
        CHECK(results1[i].id == results2[i].id);
        CHECK(results1[i].score == Approx(results2[i].score).margin(1e-5));
        CHECK(results1[i].metadata == results2[i].metadata);
    }
}
