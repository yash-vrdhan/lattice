#pragma once

#include <cstddef>
#include <functional>
#include <stdexcept>
#include <vector>

namespace lattice {

// One scored candidate. `slot` is the dense index of the vector inside the
// engine (0 .. size()-1); the owning Collection maps slots to ids/metadata.
struct Hit {
    std::size_t slot;
    float score;
};

// Returns true if the vector in `slot` may appear in the results.
using SlotFilter = std::function<bool(std::size_t slot)>;

// A search engine OWNS the vectors it searches (one contiguous copy) and
// addresses them by dense slot. The Collection owns ids and metadata.
//
// Score semantics: similarity metrics (cosine, dot product) return higher =
// better; Euclidean returns the true L2 distance, lower = better. Results of
// search() are always sorted best-first.
//
// Engines are not required to be thread-safe.
class SearchEngine {
public:
    virtual ~SearchEngine() = default;

    // Appends a vector. `slot` must equal size(); `dim` must match the
    // engine's dimension (the first add fixes it).
    virtual void add(std::size_t slot, const float* vec, std::size_t dim) = 0;

    // Up to `k` best hits among slots accepted by `filter` (nullptr = all).
    virtual std::vector<Hit> search(const float* q, std::size_t dim, std::size_t k,
                                    const SlotFilter* filter = nullptr) const = 0;

    virtual std::size_t size() const noexcept = 0;

    // The stored (possibly normalized) vector for `slot`, `dimension()` floats.
    virtual const float* vector(std::size_t slot) const = 0;

    // Overwrites the vector in `slot`. Engines that cannot do this throw.
    virtual void update(std::size_t slot, const float* vec, std::size_t dim) {
        (void)slot;
        (void)vec;
        (void)dim;
        throw std::logic_error("this search engine does not support update");
    }

    // Moves the last slot into `slot` and shrinks by one (keeps storage dense).
    // Engines that cannot do this throw.
    virtual void removeSwap(std::size_t slot) {
        (void)slot;
        throw std::logic_error("this search engine does not support remove");
    }

    virtual void clear() = 0;

    virtual void reserve(std::size_t n, std::size_t dim) {
        (void)n;
        (void)dim;
    }

    // Additions to the plan's interface: the vector dimension (0 when empty),
    // so the Collection can read stored vectors back without tracking it twice.
    virtual std::size_t dimension() const noexcept = 0;
};

}  // namespace lattice
