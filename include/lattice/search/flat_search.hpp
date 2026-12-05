#pragma once

#include <cstddef>
#include <vector>

#include <lattice/distance/distance_metric.hpp>
#include <lattice/search/search_engine.hpp>
#include <lattice/search/search_result.hpp>

namespace lattice {

// Exact brute-force search over one contiguous row-major buffer.
//
// Cosine is scored as a plain dot product: the caller (Collection) must store
// and query unit-length vectors. Euclidean ranks by squared L2 and applies
// sqrt only to the k winners. Selection uses a bounded heap of size k, so a
// query allocates O(k) regardless of collection size.
class FlatSearch : public SearchEngine {
public:
    explicit FlatSearch(MetricType metric = MetricType::Cosine);

    void add(std::size_t slot, const float* vec, std::size_t dim) override;
    std::vector<Hit> search(const float* q, std::size_t dim, std::size_t k,
                            const SlotFilter* filter = nullptr) const override;
    std::size_t size() const noexcept override { return count_; }
    const float* vector(std::size_t slot) const override;
    void update(std::size_t slot, const float* vec, std::size_t dim) override;
    void removeSwap(std::size_t slot) override;
    void clear() override;
    void reserve(std::size_t n, std::size_t dim) override;
    std::size_t dimension() const noexcept override { return dim_; }

    MetricType metricType() const noexcept { return metric_; }

private:
    MetricType metric_;
    std::size_t dim_ = 0;
    std::size_t count_ = 0;
    std::vector<float> data_;  // count_ * dim_ floats, row-major by slot
};

}  // namespace lattice
