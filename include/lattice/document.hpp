#pragma once

#include <string>
#include <vector>

#include <lattice/metadata.hpp>

namespace lattice {

struct Document {
    std::string id;
    std::vector<float> embedding;
    Metadata metadata;
};

}  // namespace lattice
