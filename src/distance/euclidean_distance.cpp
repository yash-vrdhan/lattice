#include <lattice/distance/euclidean_distance.hpp>

#include <cmath>
#include <stdexcept>

#include <lattice/distance/kernels.hpp>

namespace lattice {

float EuclideanDistance::compute(const std::vector<float>& lhs,
                                 const std::vector<float>& rhs) const {
    if (lhs.empty() || rhs.empty()) {
        throw std::invalid_argument("euclidean distance requires non-empty vectors");
    }

    if (lhs.size() != rhs.size()) {
        throw std::invalid_argument("euclidean distance requires equal dimensions");
    }

    return std::sqrt(kernels::l2sq(lhs.data(), rhs.data(), lhs.size()));
}

}  // namespace lattice
