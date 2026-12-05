#pragma once

#include <vector>

#include <lattice/distance/distance_metric.hpp>

namespace lattice {

class CosineSimilarity : public DistanceMetric {
public:
    float compute(const std::vector<float>& lhs,
                  const std::vector<float>& rhs) const override;

    MetricType type() const override { return MetricType::Cosine; }
    bool isSimilarity() const override { return true; }
};

}  // namespace lattice
