#pragma once

#include <cmath>
#include <cstddef>

namespace lattice::kernels {

// Scalar kernels on raw float pointers. Each uses four independent
// accumulators so clang and gcc can auto-vectorize the loop without
// intrinsics (a single accumulator forms a serial dependency chain and, without
// -ffast-math, cannot be reassociated). The result is therefore not bit-identical to a
// naive left-to-right sum, but it is deterministic for a given n.

inline float dot(const float* a, const float* b, std::size_t n) noexcept {
    float s0 = 0.0F, s1 = 0.0F, s2 = 0.0F, s3 = 0.0F;
    std::size_t i = 0;
    for (; i + 4 <= n; i += 4) {
        s0 += a[i] * b[i];
        s1 += a[i + 1] * b[i + 1];
        s2 += a[i + 2] * b[i + 2];
        s3 += a[i + 3] * b[i + 3];
    }
    for (; i < n; ++i) {
        s0 += a[i] * b[i];
    }
    return (s0 + s1) + (s2 + s3);
}

// Squared Euclidean distance.
inline float l2sq(const float* a, const float* b, std::size_t n) noexcept {
    float s0 = 0.0F, s1 = 0.0F, s2 = 0.0F, s3 = 0.0F;
    std::size_t i = 0;
    for (; i + 4 <= n; i += 4) {
        const float d0 = a[i] - b[i];
        const float d1 = a[i + 1] - b[i + 1];
        const float d2 = a[i + 2] - b[i + 2];
        const float d3 = a[i + 3] - b[i + 3];
        s0 += d0 * d0;
        s1 += d1 * d1;
        s2 += d2 * d2;
        s3 += d3 * d3;
    }
    for (; i < n; ++i) {
        const float d = a[i] - b[i];
        s0 += d * d;
    }
    return (s0 + s1) + (s2 + s3);
}

inline float norm(const float* a, std::size_t n) noexcept {
    return std::sqrt(dot(a, a, n));
}

// Scales `a` to unit length in place and returns the original norm.
// A zero vector is left untouched and 0 is returned.
inline float normalize(float* a, std::size_t n) noexcept {
    const float len = norm(a, n);
    if (len > 0.0F) {
        const float inv = 1.0F / len;
        for (std::size_t i = 0; i < n; ++i) {
            a[i] *= inv;
        }
    }
    return len;
}

}  // namespace lattice::kernels
