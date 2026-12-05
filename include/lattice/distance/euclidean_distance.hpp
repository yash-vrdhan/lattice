#pragma once

#include <vector>

#include <lattice/distance/distance_metric.hpp>

namespace lattice {

class EuclideanDistance : public DistanceMetric {
public:
    float compute(const std::vector<float>& lhs,
                  const std::vector<float>& rhs) const override;

    MetricType type() const override { return MetricType::Euclidean; }
    bool isSimilarity() const override { return false; }
};

}  // namespace lattice