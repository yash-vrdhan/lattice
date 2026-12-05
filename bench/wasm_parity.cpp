// Native side of web/test_wasm.mjs. Reads base/query .fvecs, runs the same
// configurations the WASM test runs (through lattice::Collection, like the C
// API) and prints JSON: { "<name>": [ { "ids": [...], "scores": [...] }, ... ] }.
//
//   wasm_parity base.fvecs query.fvecs [k=10]
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <lattice/collection.hpp>
#include <lattice/distance/dot_product.hpp>
#include <lattice/distance/euclidean_distance.hpp>

namespace {

std::vector<float> readFvecs(const std::string& path, std::size_t& dim) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<float> out;
    dim = 0;
    for (;;) {
        std::int32_t d = 0;
        if (!in.read(reinterpret_cast<char*>(&d), sizeof(d))) break;
        if (d <= 0 || (dim != 0 && static_cast<std::size_t>(d) != dim)) throw std::runtime_error("bad fvecs: " + path);
        dim = static_cast<std::size_t>(d);
        const std::size_t old = out.size();
        out.resize(old + dim);
        if (!in.read(reinterpret_cast<char*>(out.data() + old), static_cast<std::streamsize>(dim * sizeof(float)))) {
            throw std::runtime_error("truncated fvecs: " + path);
        }
    }
    return out;
}

struct Run {
    const char* name;
    std::shared_ptr<lattice::DistanceMetric> metric;
    lattice::IndexConfig cfg;
    std::size_t ef;  // 0 = default
};

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 3) {
            std::fprintf(stderr, "usage: wasm_parity base.fvecs query.fvecs [k]\n");
            return 2;
        }
        const std::size_t k = argc > 3 ? std::stoul(argv[3]) : 10;
        std::size_t dim = 0, qdim = 0;
        const auto base = readFvecs(argv[1], dim);
        const auto queries = readFvecs(argv[2], qdim);
        if (dim != qdim || dim == 0) throw std::runtime_error("dimension mismatch");
        const std::size_t n = base.size() / dim, nq = queries.size() / dim;

        lattice::IndexConfig hnsw;
        hnsw.type = lattice::IndexType::Hnsw;
        hnsw.hnsw.M = 16;
        hnsw.hnsw.ef_construction = 200;
        hnsw.hnsw.seed = 42;
        const std::vector<Run> runs = {
            {"flat_cosine", std::make_shared<lattice::CosineSimilarity>(), {}, 0},
            {"flat_l2", std::make_shared<lattice::EuclideanDistance>(), {}, 0},
            {"hnsw_cosine", std::make_shared<lattice::CosineSimilarity>(), hnsw, 64},
        };

        std::printf("{");
        for (std::size_t r = 0; r < runs.size(); ++r) {
            lattice::Collection col(runs[r].metric, runs[r].cfg);
            std::vector<lattice::Document> docs;
            docs.reserve(n);
            for (std::size_t i = 0; i < n; ++i) {
                docs.push_back({std::to_string(i),
                                std::vector<float>(base.begin() + static_cast<std::ptrdiff_t>(i * dim),
                                                   base.begin() + static_cast<std::ptrdiff_t>((i + 1) * dim)),
                                {}});
            }
            col.insertBatch(std::move(docs));
            if (runs[r].ef > 0) col.setEfSearch(runs[r].ef);
            std::printf("%s\"%s\":[", r ? "," : "", runs[r].name);
            for (std::size_t qi = 0; qi < nq; ++qi) {
                const std::vector<float> q(queries.begin() + static_cast<std::ptrdiff_t>(qi * dim),
                                           queries.begin() + static_cast<std::ptrdiff_t>((qi + 1) * dim));
                const auto res = col.search(q, k);
                std::printf("%s{\"ids\":[", qi ? "," : "");
                for (std::size_t i = 0; i < res.size(); ++i) std::printf("%s\"%s\"", i ? "," : "", res[i].id.c_str());
                std::printf("],\"scores\":[");
                for (std::size_t i = 0; i < res.size(); ++i) std::printf("%s%.9g", i ? "," : "", static_cast<double>(res[i].score));
                std::printf("]}");
            }
            std::printf("]");
        }
        std::printf("}\n");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "wasm_parity: %s\n", e.what());
        return 1;
    }
}
