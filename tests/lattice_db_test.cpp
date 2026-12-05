#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <lattice/lattice.hpp>

#include "test_util.hpp"

using Catch::Approx;

TEST_CASE("collection lifecycle", "[db]") {
    lattice::Lattice db;
    CHECK(db.collectionCount() == 0);

    auto& col1 = db.createCollection("notes");
    CHECK(db.hasCollection("notes"));
    CHECK(db.collectionCount() == 1);

    col1.insert({"note-1", {1.0F, 0.0F}, {{"title", "hello"}}});

    CHECK_THROWS_AS(db.createCollection("notes"), std::invalid_argument);

    db.createCollection("locations", std::make_shared<lattice::EuclideanDistance>());
    CHECK(db.collectionCount() == 2);
    CHECK(db.hasCollection("locations"));

    CHECK(db.listCollections().size() == 2);

    auto& notes = db.getCollection("notes");
    CHECK(notes.size() == 1);
    CHECK(notes.find("note-1").has_value());

    CHECK(db.dropCollection("notes"));
    CHECK_FALSE(db.hasCollection("notes"));
    CHECK(db.collectionCount() == 1);
    CHECK_FALSE(db.dropCollection("notes"));
}

TEST_CASE("database export and import", "[db]") {
    lattice::Lattice db;

    auto& col1 =
        db.createCollection("articles", std::make_shared<lattice::CosineSimilarity>());
    col1.insert({"art-1", {1.0F, 0.0F, 0.0F}, {{"type", "news"}}});
    col1.insert({"art-2", {0.0F, 1.0F, 0.0F}, {{"type", "tech"}}});

    auto& col2 =
        db.createCollection("coords", std::make_shared<lattice::EuclideanDistance>());
    col2.insert({"pt-1", {10.0F, 20.0F}, {{"label", "store"}}});
    col2.insert({"pt-2", {30.0F, 40.0F}, {{"label", "home"}}});

    auto snapshot = db.exportDatabase();
    REQUIRE(!snapshot.empty());

    lattice::Lattice fresh_db;
    fresh_db.importDatabase(snapshot);

    REQUIRE(fresh_db.collectionCount() == 2);
    REQUIRE(fresh_db.hasCollection("articles"));
    REQUIRE(fresh_db.hasCollection("coords"));

    auto& loaded_articles = fresh_db.getCollection("articles");
    CHECK(loaded_articles.size() == 2);
    CHECK(loaded_articles.metric().type() == lattice::MetricType::Cosine);
    auto art_res = loaded_articles.search({1.0F, 0.0F, 0.0F}, 1);
    REQUIRE(art_res.size() == 1);
    CHECK(art_res[0].id == "art-1");
    CHECK(art_res[0].score == Approx(1.0F).margin(1e-5));

    auto& loaded_coords = fresh_db.getCollection("coords");
    CHECK(loaded_coords.size() == 2);
    CHECK(loaded_coords.metric().type() == lattice::MetricType::Euclidean);
    auto coord_res = loaded_coords.search({10.0F, 20.0F}, 1);
    REQUIRE(coord_res.size() == 1);
    CHECK(coord_res[0].id == "pt-1");
    CHECK(coord_res[0].score == Approx(0.0F).margin(1e-5));
}

TEST_CASE("database file save and load", "[db]") {
    lattice_test::TempFile file("database_snapshot.latd");

    {
        lattice::Lattice db;
        auto& col = db.createCollection("items");
        col.insert({"item-1", {0.5F, 0.5F}, {{"key", "val"}}});
        db.save(file.str());
    }

    {
        lattice::Lattice db;
        db.load(file.str());
        REQUIRE(db.hasCollection("items"));
        auto& col = db.getCollection("items");
        CHECK(col.size() == 1);
        CHECK(col.find("item-1").has_value());
    }
}
