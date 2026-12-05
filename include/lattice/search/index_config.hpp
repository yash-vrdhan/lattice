#pragma once

#include <cstddef>
#include <cstdint>

namespace lattice {

enum class IndexType { Flat, Hnsw };

struct HnswParams {
    std::size_t M = 16;  // max neighbours on levels >= 1; level 0 allows M0 = 2*M
    std::size_t ef_construction = 200;
    std::size_t ef_search = 50;
    std::uint64_t seed = 42;
    bool heuristic = true;  // Malkov & Yashunin Algorithm 4 vs the M closest
};

struct IndexConfig {
    IndexType type = IndexType::Flat;
    HnswParams hnsw{};
};

}  // namespace lattice
