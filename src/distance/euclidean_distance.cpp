#include <lattice/distance/euclidean_distance.hpp>

#include <cmath>
#include <stdexcept>

namespace lattice {

float EuclideanDistance::compute(const std::vector<float>& lhs,
                                 const std::vector<float>& rhs) const {
    if (lhs.empty() || rhs.empty()) {
        throw std::invalid_argument("euclidean distance requires non-empty vectors");
    }

    if (lhs.size() != rhs.size()) {
        throw std::invalid_argument("euclidean distance requires equal dimensions");
    }

    float sum_sq = 0.0F;
    for (std::size_t i = 0; i < lhs.size(); ++i) {
        const float diff = lhs[i] - rhs[i];
        sum_sq += diff * diff;
    }

    return std::sqrt(sum_sq);
}

}  // namespace lattice
