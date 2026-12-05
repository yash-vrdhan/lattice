#pragma once

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

namespace lattice_test {

// A unique path inside the system temp dir; removed on construction and destruction.
class TempFile {
public:
    explicit TempFile(const std::string& name)
        : path_(std::filesystem::temp_directory_path() / ("lattice_test_" + name)) {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }
    ~TempFile() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    std::string str() const { return path_.string(); }

private:
    std::filesystem::path path_;
};

// Row-major clustered Gaussian data: `centres` centres ~ N(0, 1) per
// component, each point = centre + N(0, sigma). Optionally unit-normalized.
inline std::vector<float> clusteredData(std::size_t n, std::size_t dim, std::size_t centres,
                                        float sigma, unsigned seed, bool normalize,
                                        unsigned centre_seed = 7) {
    std::mt19937 cgen(centre_seed);
    std::normal_distribution<float> unit(0.0F, 1.0F);
    std::vector<float> c(centres * dim);
    for (float& x : c) {
        x = unit(cgen);
    }
    std::mt19937 gen(seed);
    std::uniform_int_distribution<std::size_t> pick(0, centres - 1);
    std::normal_distribution<float> noise(0.0F, sigma);
    std::vector<float> out(n * dim);
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t ci = pick(gen);
        float* row = out.data() + i * dim;
        double sq = 0.0;
        for (std::size_t d = 0; d < dim; ++d) {
            row[d] = c[ci * dim + d] + noise(gen);
            sq += static_cast<double>(row[d]) * row[d];
        }
        if (normalize) {
            const float inv = static_cast<float>(1.0 / std::sqrt(sq));
            for (std::size_t d = 0; d < dim; ++d) {
                row[d] *= inv;
            }
        }
    }
    return out;
}

}  // namespace lattice_test
