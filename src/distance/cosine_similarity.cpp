#include <lattice/distance/cosine_similarity.hpp>

#include <cmath>
#include <stdexcept>

namespace lattice {

float CosineSimilarity::compute(const std::vector<float>& lhs,
                              const std::vector<float>& rhs) const {
    if (lhs.empty() || rhs.empty()) {
        throw std::invalid_argument("cosine similarity requires non-empty vectors");
    }

    if (lhs.size() != rhs.size()) {
        throw std::invalid_argument("cosine similarity requires equal dimensions");
    }

    float dot_product = 0.0F;
    float lhs_norm = 0.0F;
    float rhs_norm = 0.0F;

    for (std::size_t i = 0; i < lhs.size(); ++i) {
        dot_product += lhs[i] * rhs[i];
        lhs_norm += lhs[i] * lhs[i];
        rhs_norm += rhs[i] * rhs[i];
    }

    if (lhs_norm == 0.0F || rhs_norm == 0.0F) {
        throw std::invalid_argument("cosine similarity requires non-zero vectors");
    }

    return dot_product / (std::sqrt(lhs_norm) * std::sqrt(rhs_norm));
}

}  // namespace lattice
