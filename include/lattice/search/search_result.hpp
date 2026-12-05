#pragma once

#include <string>

#include <lattice/metadata.hpp>

namespace lattice {

struct SearchResult {
    std::string id;
    float score;
    Metadata metadata;
};

}  // namespace lattice
