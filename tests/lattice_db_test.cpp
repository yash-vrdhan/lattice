#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <lattice/lattice.hpp>

namespace {

bool almostEqual(float lhs, float rhs, float epsilon = 1e-5F) {
    return std::fabs(lhs - rhs) < epsilon;
}

void testLatticeCollectionLifecycle() {
    lattice::Lattice db;
    assert(db.collectionCount() == 0);

    auto& col1 = db.createCollection("notes");
    assert(db.hasCollection("notes"));
    assert(db.collectionCount() == 1);

    col1.insert({"note-1", {1.0F, 0.0F}, {{"title", "hello"}}});

    // Duplicate name throws
    bool threw = false;
    try {
        db.createCollection("notes");
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);

    // Euclidean collection
    db.createCollection("locations", std::make_shared<lattice::EuclideanDistance>());
    assert(db.collectionCount() == 2);
    assert(db.hasCollection("locations"));

    auto names = db.listCollections();
    assert(names.size() == 2);

    // Get collection
    auto& notes = db.getCollection("notes");
    assert(notes.size() == 1);
    assert(notes.find("note-1") != nullptr);

    // Drop collection
    assert(db.dropCollection("notes"));
    assert(!db.hasCollection("notes"));
    assert(db.collectionCount() == 1);
    assert(!db.dropCollection("notes"));
}

void testDatabaseExportImport() {
    lattice::Lattice db;

    auto& col1 = db.createCollection("articles", std::make_shared<lattice::CosineSimilarity>());
    col1.insert({"art-1", {1.0F, 0.0F, 0.0F}, {{"type", "news"}}});
    col1.insert({"art-2", {0.0F, 1.0F, 0.0F}, {{"type", "tech"}}});

    auto& col2 = db.createCollection("coords", std::make_shared<lattice::EuclideanDistance>());
    col2.insert({"pt-1", {10.0F, 20.0F}, {{"label", "store"}}});
    col2.insert({"pt-2", {30.0F, 40.0F}, {{"label", "home"}}});

    // Export database snapshot to in-memory byte buffer
    auto snapshot = db.exportDatabase();
    assert(!snapshot.empty());

    // Import into fresh database
    lattice::Lattice fresh_db;
    fresh_db.importDatabase(snapshot);

    assert(fresh_db.collectionCount() == 2);
    assert(fresh_db.hasCollection("articles"));
    assert(fresh_db.hasCollection("coords"));

    auto& loaded_articles = fresh_db.getCollection("articles");
    assert(loaded_articles.size() == 2);
    assert(loaded_articles.metric().type() == lattice::MetricType::Cosine);
    auto art_res = loaded_articles.search({1.0F, 0.0F, 0.0F}, 1);
    assert(art_res.size() == 1);
    assert(art_res[0].id == "art-1");
    assert(almostEqual(art_res[0].score, 1.0F));

    auto& loaded_coords = fresh_db.getCollection("coords");
    assert(loaded_coords.size() == 2);
    assert(loaded_coords.metric().type() == lattice::MetricType::Euclidean);
    auto coord_res = loaded_coords.search({10.0F, 20.0F}, 1);
    assert(coord_res.size() == 1);
    assert(coord_res[0].id == "pt-1");
    assert(almostEqual(coord_res[0].score, 0.0F));
}

void testDatabaseFileSaveLoad() {
    const std::string test_db_path = "test_database_snapshot.latd";
    std::filesystem::remove(test_db_path);

    {
        lattice::Lattice db;
        auto& col = db.createCollection("items");
        col.insert({"item-1", {0.5F, 0.5F}, {{"key", "val"}}});
        db.save(test_db_path);
    }

    {
        lattice::Lattice db;
        db.load(test_db_path);
        assert(db.hasCollection("items"));
        auto& col = db.getCollection("items");
        assert(col.size() == 1);
        assert(col.find("item-1") != nullptr);
    }

    std::filesystem::remove(test_db_path);
}

}  // namespace

int main() {
    testLatticeCollectionLifecycle();
    testDatabaseExportImport();
    testDatabaseFileSaveLoad();
    std::cout << "All Lattice DB tests passed!" << std::endl;
    return 0;
}
