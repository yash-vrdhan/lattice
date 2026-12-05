#include <lattice/search/flat_search.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <lattice/distance/kernels.hpp>

namespace lattice {

FlatSearch::FlatSearch(MetricType metric) : metric_(metric) {}

void FlatSearch::add(std::size_t slot, const float* vec, std::size_t dim) {
    if (slot != count_) {
        throw std::invalid_argument("slot must equal size()");
    }
    if (dim == 0) {
        throw std::invalid_argument("vector dimension cannot be zero");
    }
    if (count_ == 0) {
        dim_ = dim;
    } else if (dim != dim_) {
        throw std::invalid_argument("vector dimension mismatch");
    }
    data_.insert(data_.end(), vec, vec + dim);
    ++count_;
}

std::vector<Hit> FlatSearch::search(const float* q, std::size_t dim, std::size_t k,
                                    const SlotFilter* filter) const {
    if (count_ == 0 || k == 0) {
        return {};
    }
    if (dim != dim_) {
        throw std::invalid_argument("query dimension mismatch");
    }

    std::vector<Hit> hits;
    hits.reserve(count_);
    const float qnorm = kernels::norm(q, dim_);

    for (std::size_t slot = 0; slot < count_; ++slot) {
        if (filter != nullptr && !(*filter)(slot)) {
            continue;
        }
        const float* row = data_.data() + slot * dim_;
        float score = 0.0F;
        switch (metric_) {
            case MetricType::Cosine: {
                const float denom = qnorm * kernels::norm(row, dim_);
                score = denom > 0.0F ? kernels::dot(row, q, dim_) / denom : 0.0F;
                break;
            }
            case MetricType::Euclidean:
                score = std::sqrt(kernels::l2sq(row, q, dim_));
                break;
            case MetricType::DotProduct:
                score = kernels::dot(row, q, dim_);
                break;
        }
        hits.push_back(Hit{slot, score});
    }

    const bool similarity = metric_ != MetricType::Euclidean;
    const auto better = [similarity](const Hit& a, const Hit& b) {
        if (a.score != b.score) {
            return similarity ? a.score > b.score : a.score < b.score;
        }
        return a.slot < b.slot;
    };
    const std::size_t n = std::min(k, hits.size());
    std::partial_sort(hits.begin(), hits.begin() + static_cast<std::ptrdiff_t>(n),
                      hits.end(), better);
    hits.resize(n);
    return hits;
}

const float* FlatSearch::vector(std::size_t slot) const {
    if (slot >= count_) {
        throw std::out_of_range("slot out of range");
    }
    return data_.data() + slot * dim_;
}

void FlatSearch::update(std::size_t slot, const float* vec, std::size_t dim) {
    if (slot >= count_) {
        throw std::out_of_range("slot out of range");
    }
    if (dim != dim_) {
        throw std::invalid_argument("vector dimension mismatch");
    }
    std::copy(vec, vec + dim, data_.begin() + static_cast<std::ptrdiff_t>(slot * dim_));
}

void FlatSearch::removeSwap(std::size_t slot) {
    if (slot >= count_) {
        throw std::out_of_range("slot out of range");
    }
    const std::size_t last = count_ - 1;
    if (slot != last) {
        std::copy(data_.begin() + static_cast<std::ptrdiff_t>(last * dim_),
                  data_.begin() + static_cast<std::ptrdiff_t>((last + 1) * dim_),
                  data_.begin() + static_cast<std::ptrdiff_t>(slot * dim_));
    }
    data_.resize(last * dim_);
    --count_;
    if (count_ == 0) {
        dim_ = 0;
    }
}

void FlatSearch::clear() {
    data_.clear();
    count_ = 0;
    dim_ = 0;
}

void FlatSearch::reserve(std::size_t n, std::size_t dim) {
    data_.reserve(n * dim);
}

}  // namespace lattice
