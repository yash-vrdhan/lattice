#include <lattice/distance/dot_product.hpp>

#include <stdexcept>

namespace lattice {

float DotProductDistance::compute(const std::vector<float>& lhs,
                                  const std::vector<float>& rhs) const {
    if (lhs.empty() || rhs.empty()) {
        throw std::invalid_argument("dot product requires non-empty vectors");
    }

    if (lhs.size() != rhs.size()) {
        throw std::invalid_argument("dot product requires equal dimensions");
    }

    float dot_product = 0.0F;
    for (std::size_t i = 0; i < lhs.size(); ++i) {
        dot_product += lhs[i] * rhs[i];
    }

    return dot_product;
}

}  // namespace lattice
