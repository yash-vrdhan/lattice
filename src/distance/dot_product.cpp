#include <lattice/distance/dot_product.hpp>

#include <stdexcept>

#include <lattice/distance/kernels.hpp>

namespace lattice {

float DotProductDistance::compute(const std::vector<float>& lhs,
                                  const std::vector<float>& rhs) const {
    if (lhs.empty() || rhs.empty()) {
        throw std::invalid_argument("dot product requires non-empty vectors");
    }

    if (lhs.size() != rhs.size()) {
        throw std::invalid_argument("dot product requires equal dimensions");
    }

    return kernels::dot(lhs.data(), rhs.data(), lhs.size());
}

}  // namespace lattice
