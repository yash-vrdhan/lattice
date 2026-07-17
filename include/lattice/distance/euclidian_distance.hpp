#pragma once

#include <vector>

namespace lattice {

class EuclideanDistance {
public:
    float compute(const std::vector<float>& lhs,
                  const std::vector<float>& rhs) const;
};

}  // namespace lattice