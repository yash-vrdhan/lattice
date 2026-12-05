#pragma once

#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include <lattice/distance/distance_metric.hpp>
#include <lattice/search/index_config.hpp>
#include <lattice/search/search_engine.hpp>

namespace lattice {

// Hierarchical Navigable Small World graph (Malkov & Yashunin, 2016/2018).
//
// - Insert-only (update/removeSwap throw std::logic_error), single-threaded and
//   deterministic: levels come from a std::mt19937_64 seeded with params.seed,
//   so the same insertion sequence always builds the same graph.
// - Metrics: Cosine and Euclidean. Cosine expects unit-length vectors (the
//   Collection normalizes) and is ranked internally by 1 - dot; Euclidean is
//   ranked by squared L2. DotProduct is rejected (not a metric space).
// - Public scores match FlatSearch: cosine similarity (dot) or true L2 distance.
//   Hits are sorted best-first, ties broken by lower slot.
// - search() mutates a scratch visited-set, so it is NOT thread-safe, even
//   though it is const.
class HnswSearch final : public SearchEngine {
public:
    explicit HnswSearch(MetricType metric, HnswParams params = {});

    void add(std::size_t slot, const float* vec, std::size_t dim) override;
    // Uses the engine's ef_search (see setEfSearch).
    std::vector<Hit> search(const float* q, std::size_t dim, std::size_t k,
                            const SlotFilter* filter = nullptr) const override;
    // Per-query ef; the effective ef is max(ef_search, k).
    std::vector<Hit> search(const float* q, std::size_t dim, std::size_t k, std::size_t ef_search,
                            const SlotFilter* filter = nullptr) const;
    std::size_t size() const noexcept override { return count_; }
    const float* vector(std::size_t slot) const override;
    void update(std::size_t slot, const float* vec, std::size_t dim) override;
    void removeSwap(std::size_t slot) override;
    void clear() override;
    void reserve(std::size_t n, std::size_t dim) override;
    std::size_t dimension() const noexcept override { return dim_; }

    void setEfSearch(std::size_t ef);
    std::size_t efSearch() const noexcept { return params_.ef_search; }
    const HnswParams& params() const noexcept { return params_; }
    MetricType metricType() const noexcept { return metric_; }

    // Bytes allocated (capacity-based) for vectors and link storage: the
    // vector buffer, level-0 links, upper-level links and per-node level
    // bookkeeping. Excludes the transient visited-set scratch.
    std::size_t memoryBytes() const noexcept;
    // Highest level currently in the graph (0 when empty or flat-only).
    std::size_t maxLevel() const noexcept { return max_level_; }

private:
    using Cand = std::pair<float, std::uint32_t>;  // (distance, node); lower is better

    float distance(const float* a, const float* b) const noexcept;
    std::size_t drawLevel();
    std::uint32_t* links(std::uint32_t node, std::size_t level) noexcept;
    const std::uint32_t* links(std::uint32_t node, std::size_t level) const noexcept;
    std::size_t maxLinks(std::size_t level) const noexcept { return level == 0 ? m0_ : params_.M; }

    // Best-first search on one layer. `eps` seeds the search; `out` receives up
    // to `ef` results sorted ascending by (distance, node).
    void searchLayer(const float* q, const std::vector<Cand>& eps, std::size_t ef,
                     std::size_t level, const SlotFilter* filter, std::vector<Cand>& out) const;
    Cand greedyClosest(const float* q, Cand ep, std::size_t level) const;
    // `cands` sorted ascending by distance to the base node; keeps at most `cap`.
    std::vector<Cand> selectNeighbours(const std::vector<Cand>& cands, std::size_t cap) const;
    void setLinks(std::uint32_t node, std::size_t level, const std::vector<Cand>& chosen);
    void addReverseLink(std::uint32_t neighbour, std::uint32_t node, std::size_t level);
    std::uint32_t nextEpoch() const noexcept;

    MetricType metric_;
    HnswParams params_;
    std::size_t m0_;
    double level_mult_;
    std::mt19937_64 rng_;

    std::size_t dim_ = 0;
    std::size_t count_ = 0;
    std::vector<float> data_;                        // count_ * dim_
    std::vector<std::uint32_t> level0_;              // count_ * (m0_ + 1): [count, ids...]
    std::vector<std::uint8_t> node_level_;           // top level of each node
    std::vector<std::vector<std::uint32_t>> upper_;  // per node: level * (M + 1); empty if level 0
    std::uint32_t entry_ = 0;
    std::size_t max_level_ = 0;

    mutable std::vector<std::uint32_t> visited_;  // epoch tags, size count_
    mutable std::uint32_t epoch_ = 0;
};

}  // namespace lattice
