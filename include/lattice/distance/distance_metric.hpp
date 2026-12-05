#pragma once

#include <vector>

namespace lattice {

enum class MetricType {
    Cosine,
    Euclidean,
    DotProduct
};

class DistanceMetric {
public:
    virtual ~DistanceMetric() = default;

    virtual float compute(const std::vector<float>& lhs,
                          const std::vector<float>& rhs) const = 0;

    virtual MetricType type() const = 0;

    // Returns true if higher scores indicate greater similarity (e.g. Cosine, DotProduct),
    // or false if lower scores indicate closer distance (e.g. Euclidean).
    virtual bool isSimilarity() const = 0;
};

}  // namespace lattice
