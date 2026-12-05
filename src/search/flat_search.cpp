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

    // Work in "lower key is better" space so one max-heap (front = worst kept
    // hit) serves every metric: similarities use -dot, Euclidean uses squared L2.
    const auto worse = [](const Hit& a, const Hit& b) {
        return a.score < b.score || (a.score == b.score && a.slot < b.slot);
    };

    const std::size_t cap = std::min(k, count_);
    std::vector<Hit> heap;
    heap.reserve(cap);

    const bool euclidean = metric_ == MetricType::Euclidean;
    const float* row = data_.data();
    for (std::size_t slot = 0; slot < count_; ++slot, row += dim_) {
        if (filter != nullptr && !(*filter)(slot)) {
            continue;
        }
        const float key = euclidean ? kernels::l2sq(row, q, dim_)
                                    : -kernels::dot(row, q, dim_);
        if (heap.size() < cap) {
            heap.push_back(Hit{slot, key});
            std::push_heap(heap.begin(), heap.end(), worse);
        } else if (key < heap.front().score) {
            // Slots ascend, so an equal key always loses the slot tie-break.
            std::pop_heap(heap.begin(), heap.end(), worse);
            heap.back() = Hit{slot, key};
            std::push_heap(heap.begin(), heap.end(), worse);
        }
    }

    std::sort_heap(heap.begin(), heap.end(), worse);  // best first
    for (Hit& hit : heap) {
        hit.score = euclidean ? std::sqrt(hit.score) : -hit.score;
    }
    return heap;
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
