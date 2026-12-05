#include <lattice/distance/cosine_similarity.hpp>

#include <cmath>
#include <stdexcept>

#include <lattice/distance/kernels.hpp>

namespace lattice {

float CosineSimilarity::compute(const std::vector<float>& lhs,
                              const std::vector<float>& rhs) const {
    if (lhs.empty() || rhs.empty()) {
        throw std::invalid_argument("cosine similarity requires non-empty vectors");
    }

    if (lhs.size() != rhs.size()) {
        throw std::invalid_argument("cosine similarity requires equal dimensions");
    }

    const float dot_product = kernels::dot(lhs.data(), rhs.data(), lhs.size());
    const float lhs_norm = kernels::dot(lhs.data(), lhs.data(), lhs.size());
    const float rhs_norm = kernels::dot(rhs.data(), rhs.data(), rhs.size());

    if (lhs_norm == 0.0F || rhs_norm == 0.0F) {
        throw std::invalid_argument("cosine similarity requires non-zero vectors");
    }

    return dot_product / (std::sqrt(lhs_norm) * std::sqrt(rhs_norm));
}

}  // namespace lattice
